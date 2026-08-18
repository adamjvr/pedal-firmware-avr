/*
 * SPDX-FileCopyrightText: 2026 Roth Amplification Ltd
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */


/*
 * AVR PLATFORM LAYER — EXECUTION MODEL
 * ====================================
 *
 * This file contains the timing-critical hardware adaptation for the
 * ATmega328P. Arduino remains the project/build shell, but deterministic
 * acquisition and transport work use AVR peripherals directly.
 *
 *                 16 MHz system clock
 *                         |
 *              +----------+----------+
 *              |                     |
 *              v                     v
 *          Timer1 CTC             USART0
 *          ~3 kHz ADC             31.25 kbaud
 *          trigger stream            MIDI
 *              |                     |
 *              v                     v
 *         ADC COMPLETE ISR       Arduino core RX
 *              |                 ring buffer
 *              v                     |
 *       six-channel snapshot          |
 *              +----------+----------+
 *                         v
 *                    foreground
 *
 * Design rules:
 *  - ISRs copy/capture state; they do not perform application policy.
 *  - multi-byte ISR-owned state is copied atomically before foreground use.
 *  - SPI transactions are foreground-only so audio/control policy remains
 *    easy to reason about.
 *  - EEPROM writes are asynchronous; no busy wait is allowed to stall the
 *    control loop for milliseconds.
 */

#include "AvrPlatform.h"

namespace PedalFirmwareAvr {
namespace {

/*
 * ISR-owned ADC state.
 *
 * Each Timer1 Compare-B event starts one conversion.  `gAdcChannel` names the
 * channel whose result will be delivered by the next ADC interrupt.  After the
 * ISR stores that result it advances ADMUX to prepare the following trigger.
 */
volatile uint16_t gAdcRaw[Config::kAnalogControlCount] = {};
volatile uint8_t gAdcChannel = 0U;
volatile uint8_t gAdcGeneration = 0U;

/*
 * USART0 is intentionally delegated to Arduino HardwareSerial.
 *
 * The AVR core already implements an interrupt-driven fixed ring buffer and
 * owns USART_RX_vect/USART_UDRE_vect.  Re-defining those vectors in a normal
 * Arduino sketch would collide with the core at link time.  Using HardwareSerial
 * here preserves the exact 31.25 kbaud hardware UART while keeping the project
 * drop-in compatible with the stock Arduino AVR Boards package.
 */


}  // namespace

void AvrPlatform::begin() {
    /*
     * Safe-output ordering matters on a pedal controller.
     *
     * We establish bypass/mute/reset GPIO states before enabling serial, ADC,
     * or SPI activity so a partially initialized system cannot accidentally
     * engage the effect path or blast an uninitialized DSP.
     */
    beginPins();
    beginSpi();
    beginMidiUart();
    beginTimer1AndAdc();
}

void AvrPlatform::beginPins() {
    /* Buttons are active LOW with AVR internal pull-ups. */
    DDRD &= static_cast<uint8_t>(~(_BV(DDD2) | _BV(DDD3)));
    PORTD |= _BV(PORTD2) | _BV(PORTD3);

    /* D4 relay, D5 status LED, D7 DSP reset are outputs. */
    DDRD |= _BV(DDD4) | _BV(DDD5) | _BV(DDD7);

    /* D8/PB0 DSP mute is an output. */
    DDRB |= _BV(DDB0);

    /*
     * Boot-safe state:
     *     relay LOW    -> true bypass
     *     status LOW   -> dark
     *     DSP mute HIGH-> muted (MODEL polarity)
     *     DSP reset LOW-> held reset until we intentionally pulse/release it
     */
    PORTD &= static_cast<uint8_t>(~(_BV(PORTD4) | _BV(PORTD5) | _BV(PORTD7)));
    PORTB |= _BV(PORTB0);
}

void AvrPlatform::beginTimer1AndAdc() {
    cli();

    /*
     * Timer1 CTC, prescaler /8:
     *
     *     timer clock = 16 MHz / 8 = 2 MHz
     *     period      = (OCR1A + 1) / 2 MHz
     *                 = 667 / 2,000,000
     *                 = 333.5 us
     *
     * Therefore Compare B fires ~2998.5 times/s.  Six conversions form one
     * complete panel frame, yielding ~499.75 frames/s.
     */
    TCCR1A = 0U;
    TCCR1B = _BV(WGM12) | _BV(CS11);
    TCNT1 = 0U;
    OCR1A = Config::kTimer1Top;
    OCR1B = Config::kTimer1AdcTriggerPoint;

    /*
     * ADC reference = AVcc, right adjusted, initial channel ADC0.
     * Digital-input buffers are disabled on ADC0..ADC5 to reduce unnecessary
     * switching current/noise on analog control pins.
     */
    ADMUX = _BV(REFS0) | 0U;
    DIDR0 = _BV(ADC0D) | _BV(ADC1D) | _BV(ADC2D) |
            _BV(ADC3D) | _BV(ADC4D) | _BV(ADC5D);

    /*
     * Auto Trigger Source ADTS=101 = Timer/Counter1 Compare Match B.
     * We preserve unrelated high bits in ADCSRB defensively.
     */
    ADCSRB = static_cast<uint8_t>((ADCSRB & 0xF8U) | _BV(ADTS2) | _BV(ADTS0));

    /*
     * ADC prescaler /128 -> 125 kHz ADC clock.
     * A normal conversion is ~13 ADC clocks (~104 us), comfortably below the
     * 333.5 us trigger spacing.
     *
     * ADSC must be set once in auto-trigger mode to arm the trigger engine.
     */
    ADCSRA = _BV(ADEN) | _BV(ADATE) | _BV(ADIE) |
             _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0) | _BV(ADSC);

    sei();
}

void AvrPlatform::beginMidiUart() {
    /*
     * Arduino HardwareSerial is itself an interrupt-driven hardware USART
     * driver; there is no bit-banged SoftwareSerial in this path.  The 16 MHz
     * ATmega328P can generate MIDI's 31,250 baud exactly.
     *
     * We intentionally do not also define USART_RX_vect/USART_UDRE_vect because
     * those vectors belong to HardwareSerial in an ordinary Arduino build.
     */
    Serial.begin(Config::kMidiBaud);
}


void AvrPlatform::beginSpi() {
    /*
     * ATmega328P hardware SPI pins:
     *   PB2/D10 SS/our DSP CS
     *   PB3/D11 MOSI
     *   PB4/D12 MISO
     *   PB5/D13 SCK
     *
     * PB2 MUST remain configured as output in master mode.  If hardware SS
     * becomes an input and is pulled low, AVR can automatically drop out of
     * master mode.
     */
    DDRB |= _BV(DDB2) | _BV(DDB3) | _BV(DDB5);
    DDRB &= static_cast<uint8_t>(~_BV(DDB4));
    PORTB |= _BV(PORTB2);  // DSP deselected

    /* SPI master, mode 0, clock = F_CPU/2 = 8 MHz via SPI2X. */
    SPCR = _BV(SPE) | _BV(MSTR);
    SPSR = _BV(SPI2X);
}

bool AvrPlatform::copyLatestAdcFrame(uint16_t out[Config::kAnalogControlCount],
                                     uint8_t& generation) {
    static uint8_t lastCopiedGeneration = 0xFFU;
    uint8_t currentGeneration;

    /*
     * ATmega328P is 8-bit, so copying six 16-bit values while ADC_vect may
     * update them would permit torn reads.  A very short atomic section gives
     * the foreground a coherent frame boundary.
     */
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        currentGeneration = gAdcGeneration;
        if (currentGeneration != lastCopiedGeneration) {
            for (uint8_t i = 0U; i < Config::kAnalogControlCount; ++i) {
                out[i] = gAdcRaw[i];
            }
        }
    }

    if (currentGeneration == lastCopiedGeneration) {
        return false;
    }

    lastCopiedGeneration = currentGeneration;
    generation = currentGeneration;
    return true;
}

bool AvrPlatform::uartReadByte(uint8_t& value) {
    if (Serial.available() <= 0) return false;
    value = static_cast<uint8_t>(Serial.read());
    return true;
}

bool AvrPlatform::uartWriteByte(uint8_t value) {
    /* Never block waiting for TX ring space; report back-pressure instead. */
    if (Serial.availableForWrite() <= 0) return false;
    return Serial.write(value) == 1U;
}

uint16_t AvrPlatform::uartRxOverflowCount() {
    /* Arduino HardwareSerial does not expose its internal RX overflow counter. */
    return 0U;
}

uint16_t AvrPlatform::uartTxOverflowCount() {
    return 0U;
}

bool AvrPlatform::bypassButtonPressed() {
    return (PIND & _BV(PIND2)) == 0U;
}

bool AvrPlatform::auxButtonPressed() {
    return (PIND & _BV(PIND3)) == 0U;
}

void AvrPlatform::setRelayEngaged(bool engaged) {
    if (engaged) PORTD |= _BV(PORTD4);
    else PORTD &= static_cast<uint8_t>(~_BV(PORTD4));
}

void AvrPlatform::setStatusLed(bool on) {
    if (on) PORTD |= _BV(PORTD5);
    else PORTD &= static_cast<uint8_t>(~_BV(PORTD5));
}

void AvrPlatform::setDspMute(bool muted) {
    if (muted) PORTB |= _BV(PORTB0);
    else PORTB &= static_cast<uint8_t>(~_BV(PORTB0));
}

void AvrPlatform::pulseDspReset() {
    /*
     * This short pulse happens only during boot.  A direct cycle loop avoids
     * pulling a delay-driven timing dependency into normal service code.
     */
    PORTD &= static_cast<uint8_t>(~_BV(PORTD7));
    for (volatile uint16_t i = 0U; i < 4000U; ++i) {
        __asm__ __volatile__("nop");
    }
    PORTD |= _BV(PORTD7);
}

void AvrPlatform::dspSelect() {
    PORTB &= static_cast<uint8_t>(~_BV(PORTB2));
}

void AvrPlatform::dspDeselect() {
    PORTB |= _BV(PORTB2);
}

uint8_t AvrPlatform::spiTransfer(uint8_t value) {
    SPDR = value;
    while ((SPSR & _BV(SPIF)) == 0U) {
        /* At 8 MHz SPI this bounded wait is approximately one microsecond. */
    }
    return SPDR;
}

void AvrPlatform::onAdcCompleteIsr() {
    /* Reading ADC combines ADCL/ADCH in the compiler-provided 16-bit register. */
    gAdcRaw[gAdcChannel] = ADC;

    ++gAdcChannel;
    if (gAdcChannel >= Config::kAnalogControlCount) {
        gAdcChannel = 0U;
        ++gAdcGeneration;
    }

    /* Preserve AVcc reference bits and select the channel for the next trigger. */
    ADMUX = static_cast<uint8_t>(_BV(REFS0) | (gAdcChannel & 0x0FU));
}


}  // namespace PedalFirmwareAvr

/*
 * ADC vector wrapper intentionally contains no policy.
 * USART vectors remain owned by Arduino HardwareSerial.
 */
ISR(ADC_vect) {
    PedalFirmwareAvr::AvrPlatform::onAdcCompleteIsr();
}
