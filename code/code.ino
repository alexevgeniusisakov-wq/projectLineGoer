// Библиотеки
#pragma region Библиотеки
#define AzimovDriver
#define pastVersion

#include "Driver.h"

// Настройки
#pragma region Настройки
#define SpeedMove 55  // Дефолтная скорость движения
#define MaxCorrect 25   // Максимальное отклонение от базовой скорости
#define TimeToCorrect 30  // Время между пересчетами (ms)
#define LeftMotorCorrect 0  // Статическая кооректеровка для левого мотора
#define RightMotorCorrect 0   // Статическая кооректеровка для правого мотора
// #define INVERTION  // Переключатель авто-инверсии
#define SLALOM   // Переключатель слалма
// #define LOG  // Переключатель логирования

// Настройки слалома
#define OFFSET_of_slalom 5               // Смещение для слалма (можно формулу)
#define OFFSET_after_slalom datasCount   // Смещение после слалма (можно формулу)
#define ObstacleDistance 10              // Расстояние до препятствия (см), при котором начинается объезд
#define HardChechTime 10               // Время между пересчетами супер поиска (ms) 
#define SectorTimeMs 250             // Длительность сведения с линии (ms)
#define SlalomSpeed 70             // Скорость движения в стороны при сведении с линии
#define TriggerPin 3             // Пин trigger ультразвукового датчика
#define EchoPin 2                // Пин echo ультразвукового датчика

// Условная компиляция
#pragma region Условная компиляция
#ifdef LOG
  // Печатаем
  #define log(str) Serial.println(str); 
#else 
  // Ничего не делаем
  #define log(str) 
#endif

// Объекты
#pragma region Объекты
Driver driver(10, 12, 7, 11, 13, 8); // Создали объект драйвера

// Переменные Насткойки
bool isInvers = false;  // Флаг инверсии
bool slalomDir = false;   // Направление сведения с линии (true — вправо, false — влево)
uint8_t timeToCorrect = TimeToCorrect;  // Время между пересчетами

// Константы
const uint8_t dataPins[]  = {A0, A1, A2, A3, A4, A5, A6, A7};   // Пин каждого из датчков
const uint8_t datasCount  = sizeof(dataPins) / sizeof(uint8_t); // Количество датчиков
const float   Kp = MaxCorrect / datasCount;                     // Коэффициент пропорциональной регуляции смещения
const uint8_t Offset_of_slalom = OFFSET_of_slalom;              // Предвычесление смещения во время слалма
const uint8_t Offset_after_slalom = OFFSET_after_slalom;        // Предвычесление смещения после слалма

// Состаяния датчиков
bool datas[datasCount];
// Последний результат смещения
int8_t lastResult = 0;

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
  driver.setDeadZone(40);
  for (uint8_t i = 0; i < datasCount; i++) {
    pinMode(dataPins[i], INPUT);
    datas[i] = 0;
  }
  pinMode(TriggerPin, OUTPUT);   // trigger ультразвукового датчика
  pinMode(EchoPin, INPUT);       // echo ультразвукового датчика

  #ifdef LOG
    Serial.begin(9600);
  #endif
  log("Pgm was started")
  float dist = 0;
  while (dist == 0 || dist > 15){ delay(100); dist = measureDistance(TriggerPin, EchoPin); }
  log("Going was started")
  driver.forward(SpeedMove);
  delay(500);
  log("Line correcting was started")
}

void loop() {
  static uint32_t timer = 0;
  if (timer <= millis()){
    timer = millis() + timeToCorrect;
    #ifdef INVERTION
      checkInversion();
    #endif
    #ifdef SLALOM
      if(!slalom()) lineGoing();
    #else
      lineGoing();
    #endif
  }
}

/** Слалом: при обнаружении препятствия намеренно сводит робота с линии
  * в одну сторону по флагу slalomDir. Возвращает true, если объезд активен.*/
bool slalom() {
  static bool active = false;
  static uint32_t endTime = 0;
  static uint8_t sector = 0;
  float dist = 0;
  // if(!active) 
  dist = measureDistance(TriggerPin, EchoPin);

  if (!active && dist < ObstacleDistance && dist != 0) {
    active = true;
    endTime = millis() + SectorTimeMs;
    lastResult = (slalomDir) ? Offset_of_slalom : (0 - Offset_of_slalom);
    log("SlavomStart")
    log("Sector: 1")
  }

  if (active) {
    switch(sector){
      case 0:
        driver.turnInPlace(slalomDir, SlalomSpeed);   // Едем в сторону, уводя робота с линии (направление — по флагу)
        if (millis() > endTime) {         // По истечении времени сведения — останавливаем cъезд
          timeToCorrect = HardChechTime;  // Увеличиваем частоту
          sector++;                       // Меняем часть сектора
          log("Sector: 2")                // Логируем
        }
        break;
      case 1:
        int correction = lastResult * Kp;
        int leftSpeed  = SpeedMove - correction + LeftMotorCorrect;
        int rightSpeed = SpeedMove + correction + RightMotorCorrect;

        // Ограничение скорости допустимым диапазоном
        leftSpeed  = constrain(leftSpeed,  -255, 255);
        rightSpeed = constrain(rightSpeed, -255, 255);

        driver.go(leftSpeed, rightSpeed);

        if (countOffset() != lastResult) {   // По нахождении на линиию — останавливаем дугу
          timeToCorrect = TimeToCorrect; // Уменьшаем частоту
          slalomDir = !slalomDir;   // Меняем направление дуги
          sector++;                 // Меняем часть сектора
          log("Sector: 3")          // Логируем
        }
        break;
      case 2:
        active = false;
        sector = 0;
        lastResult = (slalomDir) ? Offset_after_slalom : (0 - Offset_after_slalom);
        log("SlalomStop")   // Логируем
        break;
      default:
        sector = 0;
      break;
    }
    return true;
  }
  return false;
}

// Движение по линии с использованием countOffset()
void lineGoing() {
  int8_t offset = countOffset();
  log("offset: " + String(offset))

  int correction = offset * Kp;
  int leftSpeed  = SpeedMove - correction + LeftMotorCorrect;
  int rightSpeed = SpeedMove + correction + RightMotorCorrect;

  // Ограничение скорости допустимым диапазоном
  leftSpeed  = constrain(leftSpeed,  -255, 255);
  rightSpeed = constrain(rightSpeed, -255, 255);

  driver.go(leftSpeed, rightSpeed);
}

// Определение инверсной линии по двум крайним датчикам:
// если оба крайних видят линию — меняем флаг инверсии
void checkInversion() {
  getDatas();
  bool left  = datas[0];
  bool right = datas[datasCount - 1];
  if (left && right) isInvers = !isInvers;
}

// Считает смещение линии от центра
int8_t countOffset(){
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
  int8_t result = afterLine - beforeLine;
  if(abs(result) == datasCount) result = lastResult;
  lastResult = result;
  return result;
}

// Получает имформацию о датчиках
void getDatas() {
  for (uint8_t i = 0; i < datasCount; i++) {
    bool raw = analogRead(dataPins[i]) > 950;
    datas[i] = isInvers ? (!raw) : raw;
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
  // Таймаут 5000 мкс (~86 см), чтобы не зависнуть при отсутствии эха
  unsigned long duration = pulseIn(echoPin, HIGH, 5000UL);

  // Переводим время в расстояние: скорость звука ~0.0343 см/мкс, делим на 2 — туда-обратно
  constexpr float SPEED_OF_SOUND_CM_PER_US = 0.0343f;
  float distance = SPEED_OF_SOUND_CM_PER_US * duration / 2.0f;

  log("distance: " + String(distance))

  return distance;
}
