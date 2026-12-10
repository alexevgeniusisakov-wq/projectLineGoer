// Библиотеки
#pragma region Библиотеки
#define AzimovDriver
#define pastVersion

#include "Driver.h"

// Настройки
#pragma region Настройки
#define DeadZone 40   // Мертвая зона скорости
#define SpeedMove 100    // Дефолтная скорость движения
#define LeftMotorCorrect 0.89f // Кооректировка для левого мотора (коеффицент)
#define RightMotorCorrect 1   // Кооректировка для правого мотора (коеффицент)
#define MaxCorrect (SpeedMove - (DeadZone / min(LeftMotorCorrect, RightMotorCorrect))) /*(К)*/   // Максимальное отклонение от базовой скорости (можно формулу)
#define TimeToCorrect 0  // Время между пересчетами (ms)
// #define INVERTION  // Переключатель авто-инверсии
#define SLALOM   // Переключатель слалома
// #define LOG  // Переключатель логирования

// Настройки слалома
#define OFFSET_of_slalom 6               // Смещение для слалома (можно формулу)
#define OFFSET_after_slalom datasCount   // Смещение после слалома (можно формулу)
#define ObstacleDistance 15              // Расстояние до препятствия (см), при котором начинается объезд
#define HardChechTime 0                // Время между пересчетами супер поиска (ms) 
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

// Переменные Настройки
bool isInvers = false;  // Флаг инверсии
bool slalomDir = false;   // Направление сведения с линии (true — вправо, false — влево)
uint8_t timeToCorrect = TimeToCorrect;  // Время между пересчетами

// Константы
const uint8_t dataPins[]  = {A0, A1, A2, A3, A4, A5, A6, A7};   // Пин каждого из датчков
const uint8_t datasCount  = sizeof(dataPins) / sizeof(uint8_t); // Количество датчиков
const float   Kp = (MaxCorrect) / ((datasCount - 2) * (datasCount - 2));             // Коэффициент пропорциональной регуляции смещения
const uint8_t Offset_of_slalom = OFFSET_of_slalom;              // Предвычисление смещения во время слалома
const uint8_t Offset_after_slalom = OFFSET_after_slalom;        // Предвычисление смещения после слалома

// Состаяния
bool datas[datasCount];

// Объекты
#pragma region Объекты

// Прототипы функций
bool isLineDetected();
void getDatas();
void checkInversion();
void lineGoing();
bool slalom();
float measureDistance(int triggerPin, int echoPin);

// Объект драйвера
Driver driver(10, 12, 7, 11, 13, 8);

class {
  public:
  // Последний результат смещения
  int8_t lastResult = 0;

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
    if(abs(result) != datasCount) {
      lastResult = result;
    }
    log("offset: " + String(lastResult))
    return lastResult;
  }
}offset;

// Программа
#pragma region Программа

void setup() {
  driver.setDeadZone(40);
  driver.setCorrection(LeftMotorCorrect, RightMotorCorrect);
  for (uint8_t i = 0; i < datasCount; i++) {
    pinMode(dataPins[i], INPUT);
    datas[i] = 0;
  }
  pinMode(TriggerPin, OUTPUT);   // trigger ультразвукового датчика
  pinMode(EchoPin, INPUT);       // echo ультразвукового датчика

  #ifdef LOG
    Serial.begin(115200);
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
  if (true /*timer <= millis()*/){
    // timer = millis() + timeToCorrect;
    #ifdef INVERTION
      checkInversion();
    #endif
    #ifdef SLALOM
      bool isSlalom = slalom();
      if(!isSlalom) {
        lineGoing();
      }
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
  
  if(!active) {
    dist = measureDistance(TriggerPin, EchoPin);
    if (dist < ObstacleDistance && dist != 0) {
      active = true;
      endTime = millis() + SectorTimeMs;
      offset.lastResult = (slalomDir) ? Offset_of_slalom : (0 - Offset_of_slalom);
      log("SlalomStart")  // Логируем старт
      log("Sector: 0")    // Логируем начало 1го сектора
    }
  } else {
    if(sector == 0) {
      driver.turnInPlace(slalomDir, SlalomSpeed);   // Едем в сторону, уводя робота с линии (направление — по флагу)
      if (millis() > endTime) {         // По истечении времени сведения — останавливаем cъезд
        timeToCorrect = HardChechTime;  // Увеличиваем частоту
        sector++;                       // Меняем часть сектора
        log("Sector: 1")                // Логируем начало 2го сектора
      }
    } else if(sector == 1){
      int correction = offset.lastResult * abs(offset.lastResult) * Kp;
      int leftSpeed  = SpeedMove;
      int rightSpeed = SpeedMove;

      if(correction > 0){
        leftSpeed  -= correction;
      } else {
        rightSpeed += correction;
      }

      // Ограничение скорости допустимым диапазоном
      leftSpeed  = constrain(leftSpeed,  -255, 255);
      rightSpeed = constrain(rightSpeed, -255, 255);

      driver.go(leftSpeed, rightSpeed);

      if (isLineDetected()) {   // По нахождении на линиию — останавливаем дугу
        timeToCorrect = TimeToCorrect; // Уменьшаем частоту
        slalomDir = !slalomDir;   // Меняем направление дуги
        sector++;                 // Меняем часть сектора
        log("Sector: 2")          // Логируем начало 3го сектора
      }
    } else if(sector == 2){
      active = false;   // Выходим
      sector = 0;       // Ресетаем
      // Пререстовляем ↓ переменную на виртуальное значение ↓
      offset.lastResult = (slalomDir) ? Offset_after_slalom : (0 - Offset_after_slalom);
      delay(timeToCorrect);   // Ждем (защита)
      log("SlalomStop")       // Логируем конец
    } else {
      sector = 0;     // Ресетаем
      active = false;   // Выходим
      log("SlalomStop")   // Логируем выход
    }
  }
  return active;   // Возрощаем статус объезда
}

// Движение по линии с использованием countOffset()
void lineGoing() {
  int8_t Offset = offset.countOffset();

  int correction = Offset * abs(Offset) * Kp;
  int leftSpeed  = SpeedMove;
  int rightSpeed = SpeedMove;

  if(correction > 0){
    leftSpeed  -= correction;
    // rightSpeed += correction * 0.0;
  } else {
    rightSpeed += correction;
    // leftSpeed  -= correction * 0.0;
  }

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

// Получает имформацию о датчиках
void getDatas() {
  for (uint8_t i = 0; i < datasCount; i++) {
    bool raw = analogRead(dataPins[i]) > 950;
    datas[i] = isInvers ? (!raw) : raw;
  }
}

// Есть ли линия хотя бы под одним датчиком
bool isLineDetected() {
  for (uint8_t i = 0; i < datasCount; i++) {
    bool raw_data = analogRead(dataPins[i]) > 950;
    bool data = isInvers ? (!raw_data) : raw_data;
    if (data) {
      log("isLineDetected = true")
      return true;
    }
  }
  return false;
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

  // log("distance: " + String(distance))

  return distance;
}
