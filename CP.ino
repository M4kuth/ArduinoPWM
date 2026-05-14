
const int LATCH_PIN = A2; 
const int DATA_PIN  = 12; 
const int CLOCK_PIN = 13;
const int rowPins[4] = {2, 3, 4, 5}; 
const int colPins[4] = {6, 7, 8, 11};
const int LED_ACTIVE_A = A3; 
const int LED_ACTIVE_B = A4; 


const uint8_t segment_map[] = {0xC0, 0xF9, 0xA4, 0xB0, 0x99, 0x92, 0x82, 0xF8, 0x80, 0x90};
const uint8_t digit_select[] = {0b00000001, 0b00000010, 0b00000100};

volatile uint8_t display_data[3] = {0, 0, 0};
volatile uint8_t current_digit = 0;
volatile bool show_dot = true;

enum SystemState { MODE_NORMAL, MODE_EDIT_DUTY, MODE_EDIT_PERIOD };
SystemState current_state = MODE_NORMAL;

int active_channel = 0; 
uint16_t shared_period = 2000; // Текущий период в тиках

// Храним настройки в процентах для удобства пересчета
uint8_t duty_A_pc = 50; 
uint8_t duty_B_pc = 50;
uint8_t freq_pc = 16; // Начальные ~2000 тиков в диапазоне 500-10000

long input_buffer = 0;


void initPWM() {
  pinMode(9, OUTPUT);  
  pinMode(10, OUTPUT); 
  
  TCCR1A = (1 << COM1A1) | (1 << COM1B1) | (1 << WGM11);
  TCCR1B = (1 << WGM13) | (1 << WGM12) | (1 << CS11);
  
  ICR1 = shared_period;
  // Сразу считаем тики из процентов
  OCR1A = map(duty_A_pc, 0, 100, 0, shared_period);
  OCR1B = map(duty_B_pc, 0, 100, 0, shared_period);
}

void initDisplayTimer() {
  cli();
  TCCR2A = (1 << WGM21);
  TCCR2B = (1 << CS22) | (1 << CS21); 
  OCR2A = 249; 
  TIMSK2 = (1 << OCIE2A);
  sei();
}

void initKeypad() {
  for (int i = 0; i < 4; i++) {
    pinMode(rowPins[i], OUTPUT);
    digitalWrite(rowPins[i], HIGH);
    pinMode(colPins[i], INPUT_PULLUP);
  }
}


void sendToRegisters(uint8_t segments, uint8_t digit) {
  digitalWrite(LATCH_PIN, LOW);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, digit);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, segments);
  digitalWrite(LATCH_PIN, HIGH);
}

ISR(TIMER2_COMPA_vect) {
  sendToRegisters(0xFF, 0x00); // Гасим чтобы не было засветов
 asm volatile("nop\n\t" "nop\n\t" "nop\n\t" "nop\n\t");
  uint8_t mask = segment_map[display_data[current_digit]];
  if (current_digit == 0 && show_dot) mask &= ~(1 << 7);
  sendToRegisters(mask, digit_select[current_digit]);
  current_digit = (current_digit + 1) % 3;
}

char getKey() {
  const char keyMap[4][4] = {
    {'1', '2', '3', 'A'}, {'4', '5', '6', 'B'},
    {'7', '8', '9', 'C'}, {'*', '0', '#', 'D'}
  };
  for (int r = 0; r < 4; r++) {
    digitalWrite(rowPins[r], LOW);
    for (int c = 0; c < 4; c++) {
      if (digitalRead(colPins[c]) == LOW) {
        delay(20); 
        while(digitalRead(colPins[c]) == LOW);
        digitalWrite(rowPins[r], HIGH);
        return keyMap[r][c];
      }
    }
    digitalWrite(rowPins[r], HIGH);
  }
  return 0;
}

void setup() {
  pinMode(LATCH_PIN, OUTPUT);
  pinMode(DATA_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);
  pinMode(LED_ACTIVE_A, OUTPUT);
  pinMode(LED_ACTIVE_B, OUTPUT);
  
  digitalWrite(LED_ACTIVE_A, HIGH);
  digitalWrite(LED_ACTIVE_B, LOW);
  
  initKeypad();
  initPWM();
  initDisplayTimer();
}

void loop() {
  char key = getKey();

  if (key != 0) {
    if (current_state == MODE_NORMAL) {
      if (key == 'A') { 
        active_channel = 0; 
        digitalWrite(LED_ACTIVE_A, HIGH);
        digitalWrite(LED_ACTIVE_B, LOW);
      }
      else if (key == 'B') { 
        active_channel = 1; 
        digitalWrite(LED_ACTIVE_A, LOW);
        digitalWrite(LED_ACTIVE_B, HIGH);
      }
      else if (key == '*') { current_state = MODE_EDIT_DUTY; input_buffer = 0; show_dot = false; }
      else if (key == '#') { current_state = MODE_EDIT_PERIOD; input_buffer = 0; show_dot = false; }
    } 
    else {
      // Ввод цифр с ограничением в 100%
      if (key >= '0' && key <= '9') {
        input_buffer = (input_buffer * 10) + (key - '0');
        if (input_buffer > 100) input_buffer = 100; 
      } 
     
      else if (key == '*' && current_state == MODE_EDIT_DUTY) {
        if (active_channel == 0) duty_A_pc = input_buffer;
        else duty_B_pc = input_buffer;
        
        // Пересчитываем тики из процентов относительно текущего периода
        OCR1A = map(duty_A_pc, 0, 100, 0, shared_period);
        OCR1B = map(duty_B_pc, 0, 100, 0, shared_period);
        
        current_state = MODE_NORMAL; show_dot = true;
      } 
   
      else if (key == '#' && current_state == MODE_EDIT_PERIOD) {
        freq_pc = input_buffer;
        // Обратный map: 0% -> 10000 тиков (медленно), 100% -> 500 тиков (быстро)
        shared_period = map(freq_pc, 0, 100, 10000, 500);
        ICR1 = shared_period;
        
     
        OCR1A = map(duty_A_pc, 0, 100, 0, shared_period);
        OCR1B = map(duty_B_pc, 0, 100, 0, shared_period);
        
        current_state = MODE_NORMAL; show_dot = true;
      }
      else if (key == 'C') { current_state = MODE_NORMAL; show_dot = true; }
    }
  }

  // Обновление дисплея
 if (current_state == MODE_NORMAL) {
    int adc_pin = (active_channel == 0) ? A0 : A1;
    
   
    long adc_sum = 0;
    for (int i = 0; i < 5; i++) {
      adc_sum += analogRead(adc_pin);
    }
    int avg_adc = adc_sum / 5; // Вычисляем среднее значение
    
    // Считаем вольты уже из усредненногозначения
    int val = (avg_adc * 500L) / 1023L;
    
    display_data[0] = (val / 100) % 10;
    display_data[1] = (val / 10) % 10;
    display_data[2] = val % 10;
  
  } else {
    // В режимах ввода показываем вводимые проценты
    display_data[0] = (input_buffer / 100) % 10;
    display_data[1] = (input_buffer / 10) % 10;
    display_data[2] = input_buffer % 10;
  }
}