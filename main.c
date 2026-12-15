#define F_CPU 16000000UL
#include <avr/io.h>
#include <util/delay.h>
#include <string.h>
#include <stdint.h>
#include <avr/eeprom.h>
#include "i2c.h"
#include "lcd_i2c.h"
#include "keypad.h"
#define YELLOW_LED PB6
#define GREEN_LED PD2
#define RED_LED   PD3
#define BUZZER PB0
#define LOCK_RELAY PB1
#include <stdio.h>
#include "ds3231.h"
#define BAUD 9600
#define UBRR_VALUE ((F_CPU / (16UL * BAUD)) - 1)

RTC_Time rtc;
char date_buffer[17];
char time_buffer[17];
char EEMEM ee_password[9];
uint8_t EEMEM ee_init;
uint8_t EEMEM ee_rtc_init;
char password[9];
uint16_t idle_counter = 0;
uint8_t sleep_mode = 0;
uint8_t wrong_attempts = 0;
uint16_t wrong_timeout = 0;
uint8_t menu_active = 0;
void change_password(void);
void uart_send_string(const char *str);
uint8_t get_password(char *buf, const char *title){
    uint8_t i = 0;
    char key;
    lcd_clear();
    lcd_print(title);

    while(1){
        key = keypad_getkey_timeout(4000);
        if(key == 0){
			PORTB |= (1<<YELLOW_LED)|(1<<BUZZER);
			_delay_ms(100);
			PORTB &= ~(1<<BUZZER);
			_delay_ms(1000);
			PORTB &= ~(1<<YELLOW_LED);
            lcd_clear();
			lcd_set_cursor(0,4);
            lcd_print("TIMEOUT");
            _delay_ms(1000);
			menu_active = 0;
            return 0;}

        if(key == 'D'){
            if(i > 0){
                buf[i] = '\0';
                return 1;}
            continue;}
		
		if(key == 'C'){
			memset(buf, 0, 9);
			i = 0;
			lcd_clear();
			lcd_print(title);
			continue;}

        if(key == '*'){
            if(i > 0){
                i--;
                lcd_set_cursor(1,i);
                lcd_data(' ');
                lcd_set_cursor(1,i);}
            continue;}

        if(i < 8 && key >= '0' && key <= '9'){
            buf[i] = key;
            lcd_set_cursor(1,i);
            lcd_data('*');
            i++;}
    }
}

void display_time_date(void){
    rtc_get_time(&rtc);
    sprintf(date_buffer, "%04d-%02d-%02d",
            rtc.year,
            rtc.month,
            rtc.date);
    sprintf(time_buffer, "%02d:%02d:%02d",
            rtc.hour,
            rtc.min,
            rtc.sec);
    lcd_clear();
    lcd_set_cursor(0,3);
    lcd_print(date_buffer);
    lcd_set_cursor(1,4);
    lcd_print(time_buffer);}
	
void lock_system(void){
    uart_send_string("EVENT:LOCKOUT\r\n");
    lcd_clear();
    lcd_print("SYSTEM LOCKED");

    for(uint8_t sec = 30; sec > 0; sec--){
        lcd_set_cursor(1,0);
        lcd_print("Wait ");

        char buf[3];
        sprintf(buf,"%2d",sec);
        lcd_print(buf);
        lcd_print("s ");

        PORTD ^= (1<<RED_LED);   // Blink red LED
        PORTB |= (1<<BUZZER);
        _delay_ms(100);
        PORTB &= ~(1<<BUZZER);
        _delay_ms(900);}

    PORTD &= ~(1<<RED_LED);
    wrong_attempts = 0;
	wrong_timeout = 0;
    lcd_clear();
	lcd_set_cursor(0,3);
    lcd_print("Try Again.");
    _delay_ms(1500);}
	
void uart_init(void)
{
    /* Set baud rate */
    UBRR0H = (uint8_t)(UBRR_VALUE >> 8);
    UBRR0L = (uint8_t)UBRR_VALUE;

    /* Enable transmitter and receiver */
    UCSR0B = (1 << RXEN0) | (1 << TXEN0);

    /* 8 data bits, 1 stop bit, no parity */
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}


void uart_send_char(char c)
{
    while (!(UCSR0A & (1 << UDRE0)));

    UDR0 = c;
}


void uart_send_string(const char *str)
{
    while (*str)
    {
        uart_send_char(*str);
    }
}


uint8_t uart_available(void)
{
    return (UCSR0A & (1 << RXC0));
}


char uart_receive_char(void)
{
    while (!(UCSR0A & (1 << RXC0)));

    return UDR0;
}

void remote_unlock(void)
{
    lcd_clear();
    lcd_print("REMOTE ACCESS");

    PORTD |= (1 << GREEN_LED);

    PORTB |= (1 << BUZZER);
    _delay_ms(100);
    PORTB &= ~(1 << BUZZER);

    _delay_ms(1000);

    lcd_clear();
    lcd_print("DOOR OPEN");

    PORTB |= (1 << LOCK_RELAY);

    uart_send_string("UNLOCK_OK\r\n");

    _delay_ms(5000);

    PORTB &= ~(1 << LOCK_RELAY);

    PORTD &= ~(1 << GREEN_LED);

    lcd_clear();
    lcd_print("DOOR LOCKED");

    uart_send_string("LOCKED\r\n");

    _delay_ms(2000);

    menu_active = 0;
    idle_counter = 0;
}


void process_uart_command(void)
{
    static char command[32];
    static uint8_t index = 0;

    char c;

    if (!uart_available())
        return;

    c = uart_receive_char();

    /* End of command */
    if (c == '\n' || c == '\r')
    {
        command[index] = '\0';

        if (strcmp(command, "UNLOCK") == 0)
        {
            remote_unlock();
        }
        else if (strcmp(command, "LOCK") == 0)
        {
            PORTB &= ~(1 << LOCK_RELAY);

            lcd_clear();
            lcd_print("DOOR LOCKED");

            uart_send_string("LOCK_OK\r\n");

            _delay_ms(1000);

            menu_active = 0;
        }
        else if (strcmp(command, "STATUS") == 0)
        {
            uart_send_string("STATUS:READY\r\n");
        }

        index = 0;
        memset(command, 0, sizeof(command));
    }
    else
    {
        if (index < sizeof(command) - 1)
        {
            command[index++] = c;
        }
        else
        {
            /* Command too long */
            index = 0;
            memset(command, 0, sizeof(command));

            uart_send_string("ERROR:COMMAND_TOO_LONG\r\n");
        }
    }
}

int main(void){
    char entered[9];
    char key;
    uint8_t i;
    lcd_init();
	uart_init();

    uart_send_string("ATMEGA_READY\r\n");
	
	/*RTC_Time set_time;//
	//rtc_set_time(04, 47, 30);//
    set_time.date = 11;//
    set_time.month = 8;//
    set_time.year = 2026;   // 9 July 2026*/
	DDRD |= (1<<GREEN_LED)|(1<<RED_LED);
	DDRB |= (1<<YELLOW_LED)|(1<<LOCK_RELAY)|(1<<BUZZER);
	PORTD &= ~((1<<GREEN_LED)|(1<<RED_LED));
	PORTB &= ~((1<<YELLOW_LED)|(1<<LOCK_RELAY)|(1<<BUZZER));

	if(eeprom_read_byte(&ee_init) != 0x55){
		strcpy(password, "1234");
		eeprom_update_block(password, ee_password, sizeof(password));
		eeprom_update_byte(&ee_init, 0x55);}
	else{
		eeprom_read_block(password, ee_password, sizeof(password));}
		
	if(eeprom_read_byte(&ee_rtc_init) != 0x55){
		rtc_set_date(2, 11, 8, 2026);   // day-of-week, date, month, year
		eeprom_update_byte(&ee_rtc_init, 0x55);}
	
    while(1){
		process_uart_command();
		if(idle_counter >= 30){
			sleep_mode = 1;
			lcd_clear();
			lcd_print("Sleeping...");
			_delay_ms(1000);
			lcd_command(0x08);   // LCD OFF
			lcd_backlight_off();  
			PORTB |= (1<<BUZZER);
            _delay_ms(100);
            PORTB &= ~(1<<BUZZER);
			PORTD &= ~((1<<GREEN_LED)|(1<<RED_LED));
			PORTB |=  (1<<YELLOW_LED);

			while(sleep_mode){
				char key = keypad_getkey_timeout(500);

				if(key != 0){
					sleep_mode = 0;
					PORTB |= (1<<BUZZER);
					_delay_ms(100);
					PORTB &= ~(1<<BUZZER);
					//_delay_ms(1000);
					lcd_backlight_on();
					lcd_command(0x0C);      // Display ON
					PORTB &= ~(1<<YELLOW_LED);
					lcd_clear();
					lcd_set_cursor(0,1);
					lcd_print("WELCOME BACK!.");
					for(uint8_t i = 0; i < 3; i++){
						rtc_get_time(&rtc);
						sprintf(time_buffer,"%02d:%02d:%02d",
								rtc.hour,
								rtc.min,
								rtc.sec);
						lcd_set_cursor(1,4);
						lcd_print(time_buffer);
						_delay_ms(1000);}
					idle_counter = 0;}
			}
			display_time_date();
			key = keypad_getkey_timeout(300);}
		if(menu_active == 0){
			display_time_date();
			key = keypad_getkey_timeout(300);

			if(key == 0){
				idle_counter++;
				if(wrong_attempts > 0)
				{
					wrong_timeout++;

					if(wrong_timeout >= 60)   // 60 seconds
					{
						wrong_attempts = 0;
						wrong_timeout = 0;

						lcd_clear();
						lcd_print("Attempts");
						lcd_set_cursor(1,0);
						lcd_print("Reset");
						_delay_ms(1000);
					}
				}
				continue;}

			idle_counter = 0;
			wrong_timeout = 0;
			menu_active = 1;
			lcd_clear();
			lcd_set_cursor(0,0);
			lcd_print("A = Enter PIN");
			lcd_set_cursor(1,0);
			lcd_print("B = Change PIN");
			continue;}     

		key = keypad_getkey_timeout(10000);

		if(key == 0){
			menu_active = 0;
			continue;}

		idle_counter = 0;
		wrong_timeout = 0;
		
        if(key == 'B'){
            change_password();
            continue;}
		i=0;
        entered[i] = key;
        lcd_set_cursor(0,0);
        lcd_data('*');
		i++;
		
		if(key == 'A'){
			memset(entered, 0, sizeof(entered));
			if(!get_password(entered,"Enter PIN")){
				continue;}
		}
		else{
			continue;}
		lcd_clear();

        if(strcmp(entered,password)==0){
			wrong_attempts = 0;
			wrong_timeout = 0;
			uart_send_string("EVENT:DOOR_OPEN\r\n");
            lcd_print("ACCESS GRANTED");
			PORTD |= (1<<GREEN_LED);
			PORTB |= (1<<BUZZER);
            _delay_ms(100);
            PORTB &= ~(1<<BUZZER);
            _delay_ms(100);
            PORTB |= (1<<BUZZER);
            _delay_ms(100);
            PORTB &= ~(1<<BUZZER);
			_delay_ms(1000);  
			lcd_clear();
			lcd_print("DOOR OPEN");
			PORTB |= (1<<LOCK_RELAY);    // Unlock
			_delay_ms(5000);             // Keep unlocked for 10 seconds
			PORTB &= ~(1<<LOCK_RELAY);   // Lock again
			lcd_clear();
			PORTD &= ~(1<<GREEN_LED);
			lcd_print("DOOR LOCKED");
			_delay_ms(2000);
			menu_active = 0;}
        else{
			wrong_attempts++;
			wrong_timeout = 0;
			uart_send_string("EVENT:WRONG_PIN\r\n");
			lcd_clear();
            lcd_print("WRONG PIN");
			lcd_set_cursor(1,0);

			if(wrong_attempts == 1)
				lcd_print("2 attempts left");
			else if(wrong_attempts == 2)
				lcd_print("1 attempt left");
			else
				lcd_print("Sorry!");
			PORTD |= (1<<RED_LED);
			PORTB |= (1<<BUZZER);
            _delay_ms(1000);
            PORTB &= ~(1<<BUZZER);
			_delay_ms(2000);
			PORTD &= ~(1<<RED_LED);
			_delay_ms(1000);

			if(wrong_attempts >= 3){
				lock_system();}
			menu_active = 0;}
        _delay_ms(2000);}
}

void change_password(void){ 
	PORTB |= (1<<YELLOW_LED);
    char old_pin[9];
    char new_pin[9];
    char confirm[9];
    uint8_t i;
    lcd_clear();
    lcd_print("Old PIN:");
	i=0;

	if(!get_password(old_pin,"Old PIN:"))
		return;
    if(strcmp(old_pin,password)!=0){
        lcd_clear();
        lcd_print("Wrong PIN");
		PORTD |= (1<<RED_LED);     // RED ON
        PORTB |= (1<<BUZZER);
        _delay_ms(100);
        PORTB &= ~(1<<BUZZER);
        _delay_ms(2000);
		PORTD &= ~(1<<RED_LED);
		PORTB &= ~(1<<YELLOW_LED);
		menu_active = 0;		// OFF
        return;}
    lcd_clear();
    lcd_print("New PIN:");
    i=0;
    
	if(!get_password(new_pin,"New PIN:"))
		return;
    lcd_clear();
    lcd_print("Confirm:");
    i=0;

	if(!get_password(confirm,"Confirm:"))
		return;
		
    if(strcmp(new_pin,confirm)==0){
        strcpy(password,new_pin);
		eeprom_update_block(password, ee_password, sizeof(password));
		uart_send_string("EVENT:PIN_CHANGED\r\n");
        lcd_clear();
		lcd_set_cursor(0,0);
        lcd_print("SUCCESS!");
		lcd_set_cursor(1,0);
        lcd_print("Password Updated");
		PORTD |= (1<<GREEN_LED);
        _delay_ms(100);
        PORTD &= ~(1<<GREEN_LED);
        _delay_ms(100);
        PORTD |= (1<<GREEN_LED);
        _delay_ms(100);
        PORTD &= ~(1<<GREEN_LED);
        _delay_ms(2000);
        lcd_clear();
        lcd_print(password);
        _delay_ms(3000);
		menu_active = 0;}
    else{
        lcd_clear();
        lcd_set_cursor(0,0);
        lcd_print("MISMATCH!");
		lcd_set_cursor(1,0);
        lcd_print("Check Again..");
		PORTD |= (1<<RED_LED);     // RED ON
        PORTB |= (1<<BUZZER);
        _delay_ms(100);
        PORTB &= ~(1<<BUZZER);
		PORTD &= ~(1<<RED_LED); // OFF
		_delay_ms(100);
		PORTD |= (1<<RED_LED);     // RED ON
        PORTB |= (1<<BUZZER);
        _delay_ms(100);
        PORTB &= ~(1<<BUZZER);
		PORTD &= ~(1<<RED_LED); // OFF
        _delay_ms(2000);
		menu_active = 0;}
	PORTB &= ~(1<<YELLOW_LED);}