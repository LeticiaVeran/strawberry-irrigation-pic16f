/*
 * File:    main.c
 * Authors: Leticia Veran and Valentina Ragnini
 *
 * Smart irrigation and pH control for strawberries.
 * The firmware reads the soil moisture and the pH of the reservoir, fills the
 * tank when needed, corrects the pH (ideal range: 5.5 to 6.5) and irrigates
 * until the soil moisture reaches 60%. Brown-out Reset and the Watchdog Timer
 * protect it against voltage drops and software hangs.
 *
 * Microcontroller: PIC16F877A
 * Clock: 4 MHz (XT)
 */

#include <xc.h>
#include <pic16f877a.h>
#include <stdio.h>

#define _XTAL_FREQ 4000000 // PIC clock (4 MHz)

// --- Configuration bits ---
#pragma config FOSC = XT // Oscillator: external crystal (XT)
#pragma config WDTE = ON // Watchdog Timer on: resets the chip if the firmware hangs
#pragma config PWRTE = ON // Power-up Timer on
#pragma config BOREN = ON // Brown-out Reset on: restarts after a voltage drop
#pragma config LVP = OFF // Low-voltage programming off
#pragma config CPD = OFF // Data code protection off
#pragma config WRT = OFF // Write protection off
#pragma config CP = OFF // Code protection off

// --- LCD pins (PORTD) ---
#define RS RD2
#define EN RD3
#define D4 RD4
#define D5 RD5
#define D6 RD6
#define D7 RD7

#include "lcd.h" // LCD driver

// --- Pin map (PORTC and PORTB) ---
// Outputs (PORTC, actuators)
#define ACID PORTCbits.RC0 // Acid dosing pump/valve
#define BASE PORTCbits.RC1 // Base dosing pump/valve
#define RIVER_PUMP PORTCbits.RC2 // Main pump, brings water from the river/well
#define DRAIN PORTCbits.RC3 // Drain valve, opens when the level is too high
#define SPRINKLER PORTCbits.RC4 // Sprinkler valve
#define MIXER PORTCbits.RC5 // Mixer of the reservoir

// Digital inputs (PORTB)
#define HIGH_LEVEL_2 PORTBbits.RB4 // Second high-level sensor
#define WORKING_LEVEL PORTBbits.RB6 // Working-level sensor (0 = the tank has enough water)
#define HIGH_LEVEL_1 PORTBbits.RB1 // High-level/overflow sensor (0 = too high)
#define IRRIGATION_BUTTON PORTBbits.RB2 // Forced-irrigation button

// Analog inputs: soil moisture (AN0) and pH (AN1),
// read in read_moisture() and read_ph()

// --- Global state ---
// 'volatile' because the interrupt routine changes these variables
volatile int irrigation_flag = 0; // 1 when irrigation was requested with the button
volatile int timer_flag = 0; // 1 when the time set in Timer 1 is over
volatile int ticks = 0; // Timer 1 ticks (0.5 s each)
volatile int target_ticks = 0; // Ticks to wait

// --- Function prototypes ---
unsigned int read_moisture();
unsigned int read_ph();
void show_irrigation();
void show_ph();
void setup();
void standby();
void wait_ticks(int half_seconds);

// --- Interrupt service routine ---
// Handles the button and Timer 1
void __interrupt() isr(void)
{
    // 1. External interrupt (INTF, pin RB0)
    if (INTCONbits.INTF)
    {
        INTCONbits.INTF = 0; // Clear the external interrupt flag

         // Forced irrigation requested
        irrigation_flag = 1;

    }

    // 2. Timer 1 interrupt (TMR1IF)
    if (PIR1bits.TMR1IF)
    {
        PIR1bits.TMR1IF = 0; // Clear the Timer 1 flag

        // Reload Timer 1 for 0.5 s (depends on the clock and the prescaler)
        TMR1L = 0xDC;
        TMR1H = 0x0B;

        ticks++; // One more tick (0.5 s)

        // Has the target time been reached?
        if (ticks >= target_ticks) {
            timer_flag = 1; // The wait is over
            ticks = 0;
        }
    }
}

// --- Wait that keeps the watchdog alive ---
// Timer 1 counts the time, and the loop clears the watchdog meanwhile.
void wait_ticks(int half_seconds) {
    target_ticks = half_seconds; // Time to wait, in steps of 0.5 s
    ticks = 0;
    timer_flag = 0;

    // Timer 1 start value
    TMR1L = 0xDC;
    TMR1H = 0x0B;
    T1CONbits.TMR1ON = 1; // Start Timer 1

    // Wait until the interrupt routine raises timer_flag
    while(timer_flag == 0) {
        CLRWDT(); // Feed the watchdog (avoids a reset)
    }

    T1CONbits.TMR1ON = 0; // Stop Timer 1
    timer_flag = 0;
}

void setup() {
    // Pin directions (TRIS: 0 = output, 1 = input)
    TRISB = 0b11111111; // PORTB: inputs (sensors and button)
    TRISD = 0b00000000; // PORTD: outputs (LCD)
    TRISC = 0b00000000; // PORTC: outputs (pumps and valves)

    // --- Watchdog Timer (WDT) ---
    // Slow enough for the longest routines, such as the pH adjustment
    OPTION_REGbits.nRBPU = 0; // Internal pull-ups on
    OPTION_REGbits.INTEDG = 0; // External interrupt on the falling edge

    // WDT prescaler 1:128
    // The base period is ~18 ms, so the timeout is ~2.3 s
    OPTION_REGbits.PSA = 1;
    OPTION_REGbits.PS0 = 1;
    OPTION_REGbits.PS1 = 1;
    OPTION_REGbits.PS2 = 1;

    // --- Interrupts ---
    INTCONbits.GIE = 1; // All interrupts on
    INTCONbits.INTE = 1; // External interrupt (RB0)
    INTCONbits.PEIE = 1; // Peripheral interrupts
    PIE1bits.TMR1IE = 1; // Timer 1 interrupt

    // --- Timer 1 ---
    T1CONbits.TMR1CS = 0; // Internal clock (Fosc/4)
    T1CONbits.T1CKPS0 = 1; // Prescaler 1:8
    T1CONbits.T1CKPS1 = 1;
    // Start value for 0.5 s (4 MHz, 1:8)
    TMR1L = 0xDC;
    TMR1H = 0x0B;
    T1CONbits.TMR1ON = 0; // Starts stopped

    // --- Analog-to-digital converter (ADC) ---
    ADCON1bits.PCFG0 = 0; // All analog pins (AN0-AN4)
    ADCON1bits.PCFG1 = 0;
    ADCON1bits.PCFG2 = 0;
    ADCON1bits.PCFG3 = 0;
    ADCON0bits.ADCS0 = 0; // ADC clock (Fosc/2)
    ADCON0bits.ADCS1 = 0;
    ADCON1bits.ADFM = 1; // Right-justified result
    ADRESL = 0x00;
    ADRESH = 0x00;
    ADCON0bits.ADON = 1; // Turn the ADC on

    Lcd_Init(); // Start the LCD
    PORTD = 0x00; // Clear the outputs
    PORTC = 0x00;
}

// --- Screens ---

void standby() {
    char buffer[24];

    // Soil moisture
    unsigned int moisture = read_moisture();
    sprintf(buffer, "Moisture: %u %%   ", moisture);
    Lcd_Set_Cursor(1, 1);
    Lcd_Write_String(buffer);

    // pH
    unsigned int ph_val = read_ph();
    // Two decimal places (700 -> 7.00)
    sprintf(buffer, "pH: %u.%02u             ", ph_val/100, ph_val%100);
    Lcd_Set_Cursor(2, 1);
    Lcd_Write_String(buffer);

    // Short pause, so the screen can be read
    __delay_ms(200);
    CLRWDT(); // Feed the watchdog
}

void show_irrigation() {
    char buffer[24];
    sprintf(buffer, "Irrigating...");
    Lcd_Set_Cursor(1, 1);
    Lcd_Write_String(buffer);
    sprintf(buffer, "Moisture: %u %%", read_moisture());
    Lcd_Set_Cursor(2, 1);
    Lcd_Write_String(buffer);
}

void show_ph() {
    char buffer[24];
    Lcd_Set_Cursor(1, 1);
    Lcd_Write_String("Adjusting pH   ");
    unsigned int p = read_ph();
    sprintf(buffer, "pH: %u.%02u ", p/100, p%100);
    Lcd_Set_Cursor(2, 1);
    Lcd_Write_String(buffer);
}

// --- ADC readings ---

unsigned int read_moisture() {
    // Analog channel 0 (AN0)
    ADCON0bits.CHS0 = 0; ADCON0bits.CHS1 = 0; ADCON0bits.CHS2 = 0;
    __delay_us(20); // Acquisition time
    ADCON0bits.GO = 1; // Start the conversion
    while(ADCON0bits.GO); // Wait for the conversion
    unsigned int reading = ((ADRESH << 8) + ADRESL);
    // 0-1023 to a percentage (0-100%)
    return (unsigned int)( ((unsigned long)reading * 100) / 1023 );
}

unsigned int read_ph() {
    // Analog channel 1 (AN1)
    ADCON0bits.CHS0 = 1; ADCON0bits.CHS1 = 0; ADCON0bits.CHS2 = 0;
    __delay_us(20);
    ADCON0bits.GO = 1;
    while(ADCON0bits.GO);
    unsigned int reading = ((ADRESH << 8) + ADRESL);
    // 0-1023 to pH times 100, e.g. 1023 -> 14.00, 511 -> 7.00
    // (a simplified calibration curve)
    return (unsigned int)( ((unsigned long)reading * 1400) / 1023 );
}

// --- Main ---

void main(void) {

    setup();
    char buffer[24];

    // Times in steps of 0.5 s, kept short for the simulation
    const int DOSE_TICKS = 2; // Normal dose
    const int EXTRA_DOSE_TICKS = 2; // Extra dose
    const int MIX_TICKS = 2; // Mixing time
    const int SETTLE_TICKS = 2; // Time for the pH to settle

    // --- Main loop (state machine) ---
    while(1)
    {
        CLRWDT(); // Feed the watchdog at the start of every cycle

    // --- PROTECTION (drain): highest priority, when the level is too high ---
        if (HIGH_LEVEL_1 == 0) {
            Lcd_Clear();
            Lcd_Set_Cursor(1, 1);
            Lcd_Write_String("High level!");
            Lcd_Set_Cursor(2, 1);
            Lcd_Write_String("Draining...");

            DRAIN = 1;

            // Drain until both high-level sensors are off
            while (HIGH_LEVEL_2 == 0 || HIGH_LEVEL_1 == 0) {
                CLRWDT(); // This can take long
                DRAIN = 1;
                __delay_ms(100);
            }
            DRAIN = 0; // Close the drain
            Lcd_Clear();
        }

        // --- STANDBY: shows the readings ---
        standby();

        // --- IRRIGATION CYCLE ---
        // Starts when the moisture is below 40% or when the button was pressed
        if (read_moisture() < 40 || irrigation_flag == 1) {

            // Step A: water level
            // The sensor reads 0 when the tank has enough water
            if (WORKING_LEVEL != 0) {
                // Not enough water: fill the tank
                while (WORKING_LEVEL != 0) {
                    CLRWDT();
                    Lcd_Clear();
                    Lcd_Set_Cursor(1, 1);
                    Lcd_Write_String("Pump on         ");
                    Lcd_Set_Cursor(2, 1);
                    Lcd_Write_String("Filling tank    ");

                    RIVER_PUMP = 1; // Pump on
                    __delay_ms(200);
                }
                RIVER_PUMP = 0; // Pump off at the working level
            }

            // Step B: pH adjustment
            // Target range: 5.50 to 6.50 (550 to 650)
            if (read_ph() < 550 || read_ph() > 650) {
                Lcd_Clear();

                // pH correction loop
                while (read_ph() < 550 || read_ph() > 650) {
                    CLRWDT();
                    show_ph();

                    if (read_ph() > 650) { // Too basic: add acid
                        ACID = 1;
                        // Bigger dose when the pH is far from the target
                        if (read_ph() > 750) wait_ticks(DOSE_TICKS + EXTRA_DOSE_TICKS);
                        else wait_ticks(DOSE_TICKS);
                        ACID = 0;
                    }
                    else if (read_ph() < 550) { // Too acidic: add base
                        BASE = 1;
                        // Bigger dose when the pH is far from the target
                        if (read_ph() < 450) wait_ticks(DOSE_TICKS + EXTRA_DOSE_TICKS);
                        else wait_ticks(DOSE_TICKS);
                        BASE = 0;
                    }

                    // Mix and let it settle
                    MIXER = 1;
                    wait_ticks(MIX_TICKS);
                    MIXER = 0;
                    wait_ticks(SETTLE_TICKS);
                }
            }

            // Step C: irrigation
            Lcd_Clear();
            unsigned int moisture = read_moisture();

            if (irrigation_flag == 1 && moisture >= 60) {
                // Forced irrigation with moist soil: fixed time
                Lcd_Set_Cursor(1, 1);
                Lcd_Write_String("Manual mode    ");
                Lcd_Set_Cursor(2, 1);
                Lcd_Write_String("Time: 10 s      ");

                SPRINKLER = 1;
                wait_ticks(2); // 10 s in the real system = 20 steps; shortened to 2 for the simulation
                SPRINKLER = 0;

            } else if (moisture < 60) {
                // Automatic irrigation: until the moisture reaches 60%
                while (read_moisture() < 60) {
                    CLRWDT();
                    show_irrigation();
                    SPRINKLER = 1;
                }
                SPRINKLER = 0;
            }

            irrigation_flag = 0; // End of the cycle
            Lcd_Clear();
        }

        // Nothing to do: back to standby
    }
}

