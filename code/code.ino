// Библиотеки
#pragma region Библиотеки
#define AzimovDriver
#define pastVersion

#include "Driver.h"

// Настройки
#pragma region Настройки
#define SpeedMove 80 // дефолтная скорость движения
#define MaxCorrect 80 // Максимальное отклонение от базовой скорости
#define timeToCorrect 250 // Время между пересчетами (ms)

// Настройки слалома
#define ObstacleDistance 20   // расстояние до препятствия (см), при котором начинается объезд
#define SlalomSpeed 60        // скорость движения в стороны при сведении с линии
#define SlalomTimeMs 400      // длительность сведения с линии (ms)
#define TriggerPin 3          // пин trigger ультразвукового датчика
#define EchoPin 2             // пин echo ультразвукового датчика

// Объекты
#pragma region Объекты
Driver driver; // создали объект драйвера

//Переменные Насткойки
bool isInvers = false;
bool slalomDir = true; // направление сведения с линии (true — вправо, false — влево)

// Константы
const uint8_t dataPins[]  = {A0, A1, A2, A3, A4}; // пин каждого из датчков
const uint8_t datasCount  = sizeof(dataPins) / sizeof(uint8_t);
const uint8_t lowsSpeed   = SpeedMove - MaxCorrect; // минимальная скорость
const uint8_t hightsSpeed = SpeedMove + MaxCorrect; // максиальная скорость
const uint8_t Kp = MaxCorrect / datasCount;  // Коэффициент пропорциональной регуляции смещения

// Состаяния датчиков
bool datas[datasCount];

// Прототипы функций
int8_t countOffset();
void getDatas();
void checkInversion();
void lineGoing();
bool slalom();
float measureDistance(int triggerPin, int echoPin);

// Программа
#pragma region Программа

void setup() {
  for (uint8_t i = 0; i < datasCount; i++) {
    pinMode(dataPins[i], INPUT);
    datas[i] = 0;
  }
  pinMode(TriggerPin, OUTPUT);   // trigger ультразвукового датчика
  pinMode(EchoPin, INPUT);       // echo ультразвукового датчика

  while (measureDistance(TriggerPin, EchoPin) > ObstacleDistance){}
  driver.forward(SpeedMove);
  delay(2000);
}

void loop() {
  static uint32_t timer = millis() -1;
  if (timer <= millis()){
    checkInversion();
    if (!slalom()) {
      lineGoing();
    }
    timer += timeToCorrect;
  }
}

// Движение по линии с использованием countOffset()
void lineGoing() {
  int8_t offset = countOffset();

  int correction = offset * Kp;
  int leftSpeed  = SpeedMove - correction;
  int rightSpeed = SpeedMove + correction;

  // Ограничение скорости допустимым диапазоном
  leftSpeed  = constrain(leftSpeed,  -255, 255);
  rightSpeed = constrain(rightSpeed, -255, 255);

  driver.go(leftSpeed, rightSpeed);
}

// Слалом: при обнаружении препятствия намеренно сводит робота с линии
// в одну сторону по флагу slalomDir. Возвращает true, если объезд активен.
bool slalom() {
  static bool active = false;
  static uint32_t startTime = 0;

  if (!active && measureDistance(TriggerPin, EchoPin) < ObstacleDistance) {
    active = true;
    startTime = millis();
  }

  if (active) {
    // Едем в сторону, уводя робота с линии (направление — по флагу)
    if (slalomDir) {
      driver.go(SlalomSpeed, -SlalomSpeed);  // вправо
    } else {
      driver.go(-SlalomSpeed, SlalomSpeed);  // влево
    }

    // По истечении времени сведения — останавливаем объезд
    if (millis() - startTime >= SlalomTimeMs) {
      active = false;
      slalomDir = !slalomDir; // меняем флаг в конце функции в ифе на срабатывание
    }
    return true;
  }

  return false;
}

// Определение инверсной линии по двум крайним датчикам:
// если оба крайних видят линию — меняем флаг инверсии
void checkInversion() {
  bool left  = datas[0];
  bool right = datas[datasCount - 1];
  if (left && right) isInvers = !isInvers;
}

int8_t countOffset(){
  static int8_t lastResult = 0;
  bool wasLine = 0;
  uint8_t afterLine = 0;
  uint8_t beforeLine = 0;
  getDatas();
  for(int i = 0; i < datasCount; i++){
    if(datas[i]){
      wasLine = true;
    }else{
      if(wasLine) afterLine++;
      else beforeLine++;
    }
  }
  int8_t result = beforeLine - afterLine;
  if(abs(result) == datasCount) result = (lastResult > 0) ? datasCount : 0 - datasCount;
  lastResult = result;
  return result;
}

void getDatas() {
  for (uint8_t i = 0; i < datasCount; i++) {
    bool raw = analogRead(dataPins[i]) < 500;
    datas[i] = isInvers ? !raw : raw;
  }
}


float measureDistance(int triggerPin, int echoPin) {
  // Подаём короткий импульс на trigger pin (10 мкс)
  digitalWrite(triggerPin, LOW);
  delayMicroseconds(2);
  digitalWrite(triggerPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(triggerPin, LOW);

  // Ждём импульс на echo и меряем его длительность в микросекундах
  // Таймаут 25000 мкс (~4.3 м), чтобы не зависнуть при отсутствии эха
  unsigned long duration = pulseIn(echoPin, HIGH, 25000UL);

  // Переводим время в расстояние: скорость звука ~0.0343 см/мкс, делим на 2 — туда-обратно
  constexpr float SPEED_OF_SOUND_CM_PER_US = 0.0343f;
  float distance = SPEED_OF_SOUND_CM_PER_US * duration / 2.0f;

  return distance;
}
