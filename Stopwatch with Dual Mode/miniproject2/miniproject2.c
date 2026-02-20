#include <avr/io.h>
#include <util/delay.h>
#include <avr/interrupt.h>

// ================= Global Variables =================
volatile unsigned char sec0 = 0, sec1 = 0;
volatile unsigned char min0 = 0, min1 = 0;
volatile unsigned char hour0 = 0, hour1 = 0;

unsigned char pause_flag      = 0;
unsigned char countup_flag    = 1;   // 1 = count up, 0 = count down
unsigned char countdown_flag  = 0;   // signals countdown finished

// ================= Display Function =================
void displaytime(void) {
    // Seconds (units)
    PORTA = (1 << 0);
    PORTC = (PORTC & 0xF0) | (sec0 & 0x0F);
    _delay_ms(2);
    PORTA = 0;

    // Seconds (tens)
    PORTA = (1 << 1);
    PORTC = (PORTC & 0xF0) | (sec1 & 0x0F);
    _delay_ms(2);
    PORTA = 0;

    // Minutes (units)
    PORTA = (1 << 2);
    PORTC = (PORTC & 0xF0) | (min0 & 0x0F);
    _delay_ms(2);
    PORTA = 0;

    // Minutes (tens)
    PORTA = (1 << 3);
    PORTC = (PORTC & 0xF0) | (min1 & 0x0F);
    _delay_ms(2);
    PORTA = 0;

    // Hours (units)
    PORTA = (1 << 4);
    PORTC = (PORTC & 0xF0) | (hour0 & 0x0F);
    _delay_ms(2);
    PORTA = 0;

    // Hours (tens)
    PORTA = (1 << 5);
    PORTC = (PORTC & 0xF0) | (hour1 & 0x0F);
    _delay_ms(2);
    PORTA = 0;
}

// ================= Timer1 Setup (1 sec) =================
void TIMER1_INIT(void) {
    TCCR1A = 0;

    // CTC mode, prescaler 1024
    TCCR1B = (1 << WGM12) | (1 << CS12) | (1 << CS10);

    TCNT1 = 0;
    OCR1A = 15625 - 1;   // 1 sec at 16 MHz / 1024

    TIMSK |= (1 << OCIE1A);
}

// ================= Counting =================
void countup(void) {
    sec0++;

    if (sec0 == 10) {
        sec0 = 0;
        sec1++;
    }

    if (sec1 == 6) {
        sec1 = 0;
        min0++;
    }

    if (min0 == 10) {
        min0 = 0;
        min1++;
    }

    if (min1 == 6) {
        min1 = 0;
        hour0++;
    }

    if (hour0 == 10) {
        hour0 = 0;
        hour1++;
    }

    if (hour1 == 6) {   // 60 hours rollover
        hour1 = 0;
    }
}

void countdown(void) {
    if (sec0 > 0) {
        sec0--;
    }
    else if (sec1 > 0) {
        sec1--;
        sec0 = 9;
    }
    else if (min0 > 0) {
        min0--;
        sec1 = 5;
        sec0 = 9;
    }
    else if (min1 > 0) {
        min1--;
        min0 = 9;
        sec1 = 5;
        sec0 = 9;
    }
    else if (hour0 > 0) {
        hour0--;
        min1 = 5;
        min0 = 9;
        sec1 = 5;
        sec0 = 9;
    }
    else if (hour1 > 0) {
        hour1--;
        hour0 = 9;
        min1 = 5;
        min0 = 9;
        sec1 = 5;
        sec0 = 9;
    }
    else {
        // finished
        sec0 = 0;
        sec1 = 0;
        min0 = 0;
        min1 = 0;
        hour0 = 0;
        hour1 = 0;

        countdown_flag = 1;
        PORTD |= (1 << PD0);   // buzzer/LED on
    }
}

// ================= Timer ISR =================
ISR(TIMER1_COMPA_vect) {
    if (!pause_flag) {
        if (countup_flag) {
            countup();
        }
        else if (!countdown_flag) {
            countdown();
        }
    }
}

// ================= External Interrupts =================
void INT0_INIT(void) {
    GICR  |= (1 << INT0);
    MCUCR |= (1 << ISC01);   // falling edge
}

ISR(INT0_vect) {
    // Reset
    sec0 = 0; sec1 = 0;
    min0 = 0; min1 = 0;
    hour0 = 0; hour1 = 0;

    countdown_flag = 0;

    TCCR1B &= ~((1 << CS12) | (1 << CS10));
    PORTD  &= ~(1 << PD0);
}

void INT1_INIT(void) {
    GICR  |= (1 << INT1);
    MCUCR |= (1 << ISC11) | (1 << ISC10); // rising edge
}

ISR(INT1_vect) {
    pause_flag = 1;

    TCCR1B &= ~((1 << CS12) | (1 << CS10)); // stop timer
    PORTD  &= ~(1 << PD0);
}

void INT2_INIT(void) {
    GICR   |= (1 << INT2);
    MCUCSR &= ~(1 << ISC2); // falling edge
}

ISR(INT2_vect) {
    pause_flag = 0;

    TCCR1B |= (1 << CS12) | (1 << CS10); // resume timer
}

// ================= Button Handler (with auto-repeat) =================
unsigned char button_pressed(uint8_t pin) {
    static unsigned char last_state[8] = {0};       // remembers button state
    static uint16_t hold_counter[8] = {0};          // hold duration counter
    unsigned char pressed = 0;

    if (!(PINB & (1 << pin))) {   // Button is pressed (active low)
        if (!last_state[pin]) {
            _delay_ms(20);  // debounce
            if (!(PINB & (1 << pin))) {
                pressed = 1;       // First press
                hold_counter[pin] = 0;
            }
        } else {
            // Already pressed → check for long hold
            hold_counter[pin]++;
            if (hold_counter[pin] > 500) {   // ~1 sec at ~2ms per loop
                if (hold_counter[pin] % 100 == 0) { // auto-repeat every ~200 ms
                    pressed = 1;
                }
            }
        }
        last_state[pin] = 1;
    }
    else {
        last_state[pin] = 0;
        hold_counter[pin] = 0;  // reset when released
    }

    return pressed;
}

// ================= Main =================
int main(void) {
    // I/O Setup
    DDRB = 0x00;
    PORTB = 0xFF;     // buttons input + pullups

    DDRC = 0x0F;
    PORTC &= 0xF0;    // lower nibble for BCD

    DDRA |= 0x3F;
    PORTA &= ~0x3F;   // 6 digits control

    DDRD |= (1 << PD0) | (1 << PD4) | (1 << PD5);  // outputs for buzzer/LEDs
    DDRD &= ~((1 << PD2) | (1 << PD3));            // INT0/1 inputs
    PORTD |= (1 << PD2);
    PORTD &= ~(1 << PD3);

    // Init
    INT0_INIT();
    INT1_INIT();
    INT2_INIT();
    TIMER1_INIT();

    SREG |= (1 << 7);   // enable global interrupts

    countup_flag = 1;
    pause_flag   = 0;

    PORTD |= (1 << PD4);
    TCCR1B |= (1 << CS12) | (1 << CS10);

    // ================= Main loop =================
    while (1) {
        displaytime();

        if (pause_flag) {
            if (button_pressed(PB7)) {
                countup_flag ^= 1;
                PORTD ^= (1 << PD4) | (1 << PD5);
            }

            if (button_pressed(PB6)) { // sec++
                sec0++;
                if (sec0 == 10) {
                    sec0 = 0;
                    sec1++;
                }
                if (sec1 == 6) {
                    sec1 = 0;
                }
            }

            if (button_pressed(PB5)) { // sec--
                if (sec0 > 0) {
                    sec0--;
                }
                else if (sec1 > 0) {
                    sec1--;
                    sec0 = 9;
                }
            }

            if (button_pressed(PB4)) { // min++
                min0++;
                if (min0 == 10) {
                    min0 = 0;
                    min1++;
                }
                if (min1 == 6) {
                    min1 = 0;
                }
            }

            if (button_pressed(PB3)) { // min--
                if (min0 > 0) {
                    min0--;
                }
                else if (min1 > 0) {
                    min1--;
                    min0 = 9;
                }
            }

            if (button_pressed(PB1)) { // hour++
                hour0++;
                if (hour0 == 10) {
                    hour0 = 0;
                    hour1++;
                }
                if (hour1 == 10) {
                    hour1 = 0;
                }
            }

            if (button_pressed(PB0)) { // hour--
                if (hour0 > 0) {
                    hour0--;
                }
                else if (hour1 > 0) {
                    hour1--;
                    hour0 = 9;
                }
            }
        }
    }
}
