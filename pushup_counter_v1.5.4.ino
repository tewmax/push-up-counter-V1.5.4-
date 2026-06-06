// ==========================================================================================
// PUSH-UP COUNTER FIRMWARE v1.5.4 [🎯 ADD: REST TIME CONFIG 0-60s + EEPROM SAVING]
// ระบบเครื่องนับจำนวนครั้งการวิดพื้นและคำนวณแคลอรีอัตโนมัติ (ESP32 + OLED + External EEPROM)
// ==========================================================================================

#include <FS.h>                 // เรียกใช้งานไลบรารีระบบจัดการไฟล์ภายในแฟลช (SPIFFS)
#include <Arduino.h>            // ไลบรารีมาตรฐานของระบบโครงสร้าง Arduino ESP32
#include <Wire.h>               // ไลบรารีสถาปัตยกรรม I2C สำหรับคุยกับจอ OLED และชิป EEPROM AT24C256
#include <Adafruit_GFX.h>       // ไลบรารีกราฟิกหลักสำหรับวาดรูปทรงและจัดการแบบอักษรบนหน้าจอ
#include <Adafruit_SSD1306.h>   // ไลบรารีขับชิปควบคุมหน้าจอ OLED SSD1306 ขนาด 128x64 
#include <WiFi.h>               // ไลบรารีการเชื่อมต่อเครือข่ายไร้สายไร้สายไร้สาย WiFi
#include <AsyncTCP.h>           // ไลบรารีช่วยจัดการส่งข้อมูลโปรโตคอล TCP แบบไม่บล็อกการทำงานลูป
#include <ESPAsyncWebServer.h>  // ไลบรารีสร้างเว็บเซิร์ฟเวอร์แบบอะซิงโครนัสเพื่อตรวจสอบสถิติผ่านหน้าเว็บ
#include <ESPAsyncWiFiManager.h>// ไลบรารีจัดการหน้าล็อกอินตั้งค่ารหัสผ่าน WiFi อัตโนมัติ (Captive Portal)

#define SCREEN_WIDTH 128        // กำหนดขนาดความกว้างของจอแสดงผล OLED เป็น 128 พิกเซล
#define SCREEN_HEIGHT 64        // กำหนดขนาดความสูงของจอแสดงผล OLED เป็น 64 พิกเซล
#define OLED_RESET -1           // ใช้ขา Reset ร่วมกับบอร์ด ESP32 (ไม่ได้แยกขาเดี่ยว)
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET); 

#define EEPROM_I2C_ADDR 0x50    // ตำแหน่ง Address บนบัส I2C ของชิปหน่วยความจำภายนอก AT24C256

// กำหนดตำแหน่งการจดจำตำแหน่งข้อมูลภายในชิปหน่วยความจำถาวร (ห่างบล็อกละ 4 ไบต์)
#define ADDR_REPS        0      // เก็บค่ายอดเป้าหมายจำนวนครั้งของการวิดพื้นต่อเซ็ต (Target per Set)
#define ADDR_SETS        4      // เก็บค่ายอดเป้าหมายจำนวนเซ็ตทั้งหมดที่ต้องเล่น (Total Sets)
#define ADDR_TH_DOWN     8      // เก็บค่าระยะทางขอบเขตล่างสุดของการก้มตัวลงไปวิดพื้น (Threshold Down)
#define ADDR_TH_UP       12     // เก็บค่าระยะทางขอบเขตบนสุดของการดันตัวขึ้นสุด (Threshold Up)
#define ADDR_WEIGHT      16     // เก็บค่าน้ำหนักตัวของผู้ใช้งานเพื่อเอาไปคิดแคลอรี (Body Weight)
#define ADDR_REST_TM     20     // 🎯 [NEW v1.5.4] เก็บค่าเวลาพักระหว่างเซ็ต (Rest Duration in Seconds)

// กำหนดหมายเลขขา GPIO ของบอร์ด ESP32 ที่เชื่อมต่อกับอุปกรณ์ภายนอก
#define TRIG_PIN    14          // ขาปล่อยคลื่น Ultrasonic Trigger (HC-SR04)
#define ECHO_PIN    13          // ขารับคลื่นสะท้อน Ultrasonic Echo (HC-SR04)
#define BUZZER_PIN  19          // ขาสัญญาณขับเสียงออกลำโพงบัซเซอร์ (Buzzer)
#define BTN_TARGET  36          // ปุ่มกดตั้งค่าเป้าหมายจำนวนครั้ง (Target) / ค่าบวกเพิ่ม (+)
#define BTN_SET     39          // ปุ่มกดตั้งค่าจำนวนเซ็ต (Set) / ค่าลบลง (-)
#define BTN_RESET   34          // ปุ่มกดรีเซ็ตเคลียร์สถิติใหม่ / กดค้างเพื่อตั้งค่าน้ำหนักตัว
#define BTN_START   35          // ปุ่มกดเริ่มหรือหยุดชั่วคราว (Start / Pause) / ปุ่มตกลงยืนยันค่า
#define SWITCH_MODE 23          // สวิตช์แบบโยกเลือกสลับระหว่างโหมด Online (WiFi) หรือโหมด Offline
#define BTN_TIMER   33          // ปุ่มกดสำหรับสลับหน้าจอโหมดดูเวลาและตั้งค่าระยะเซนเซอร์ (Timer/Mode)

#define FW_VERSION "V1.5.4"     // เลขรหัสประจำเวอร์ชันซอฟต์แวร์เฟิร์มแวร์
#define FW_DATE    "2026-06-06" // วันที่อัปเดตและพัฒนาซอฟต์แวร์เวอร์ชันล่าสุด

// ตัวแปรควบคุมระบบสถานะของการออกกำลังกาย (State Machine)
enum WorkoutState { STATE_IDLE, STATE_RUNNING, STATE_RESTING, STATE_COMPLETE };
WorkoutState workoutState = STATE_IDLE; 

int restDurationSec = 3;        // 🎯 [NEW v1.5.4] ตัวแปรเวลาพักระหว่างเซ็ตเริ่มต้น (วินาที) ตั้งค่าได้ 0-60 วินาที
unsigned long restStartTime = 0;   // แสตมป์เวลาเริ่มต้นเข้าสู่ช่วงพักเหนื่อย
int lastRestCountdown = -1;     // ตัวเลขนับถอยหลังช่วงเวลาพักเหนื่อยรอบล่าสุด

int count = 0;                  // จำนวนครั้งวิดพื้นปัจจุบันที่ทำได้ในเซ็ตนี้
int totalCount = 0;             // จำนวนครั้งวิดพื้นสะสมรวมทั้งหมดทุกเซ็ต
int targetPerSet = 10;          // เป้าหมายจำนวนครั้งที่ต้องทำให้ครบใน 1 เซ็ต
int currentSet = 1;             // หมายเลขลำดับเซ็ตปัจจุบันที่กำลังทำอยู่
int totalSets = 1;              // เป้าหมายจำนวนเซ็ตทั้งหมดที่วางแผนไว้
bool isDown = false;            // แฟล็กตรวจสอบลอจิกว่าระยะร่างกายก้มลงไปถึงเกณฑ์ขอบเขตล่างแล้วหรือยัง
bool isOnlineMode = true;       // แฟล็กเก็บสถานะการทำงานระบบเครือข่ายเครือข่าย WiFi 

unsigned long lastCountTime = 0; // แสตมป์เวลาล่าสุดที่มีการนับครั้งสำเร็จ
#define COUNT_COOLDOWN_MS 400   // ช่วงเวลาบล็อกการตรวจจับซ้ำซ้อนหลังจังหวะดันตัวขึ้น (ป้องกันการเบิ้ลตัวเลข)

int threshDown = 15;            // ระยะทางเริ่มต้นที่ตรวจจับว่าก้มสุด (หน่วยเป็นเซนติเมตร)
int threshUp = 25;              // ระยะทางเริ่มต้นที่ตรวจจับว่าดันตัวขึ้นสุด (หน่วยเป็นเซนติเมตร)

float bodyWeight = 70.0;        // น้ำหนักตัวผู้ใช้งานเริ่มต้น (ใช้คำนวณอัตราเผาผลาญพลังงาน)
float caloriesBurned = 0.0;     // ยอดสะสมจำนวนพลังงานความร้อนที่ถูกเผาผลาญออกไป (กิโลแคลอรี)

unsigned long lastDebounceTime = 0;    // ตัวแปรเวลาช่วยป้องกันแรงดันไฟกระชากที่ขาปุ่มกด (Debounce)
unsigned long lastMeasureTime = 0;     // แสตมป์รอบความถี่จังหวะส่งคลื่น Ultrasonic ส่งสัญญาณวัดระยะ
unsigned long resetPressStartTime = 0; // ตัวจับเวลาวินาทีกดปุ่ม RESET ค้างเอาไว้เพื่อตรวจสอบ
bool resetButtonPressed = false;       // แฟล็กจดจำสภาวะการกดค้างของปุ่มรีเซ็ต

unsigned long targetBtnPressStart = 0; // เวลาเริ่มต้นกดปุ่ม Target ค้าง
bool targetBtnActive = false;          // สภาวะทำงานปุ่มเพิ่มค่าทำงานค้างอยู่
unsigned long setBtnPressStart = 0;    // เวลาเริ่มต้นกดปุ่ม Set ค้าง
bool setBtnActive = false;             // สภาวะทำงานปุ่มลดค่าทำงานค้างอยู่
unsigned long lastRepeatTime = 0;      // ช่วงความเร็วในการเลื่อนเพิ่มหรือลดตัวเลขอัตโนมัติ (Auto-Repeat)

unsigned long workoutStartTime = 0;    // เวลาเริ่มต้นวินาทีแรกที่เริ่มออกกำลังกายในระบบ
unsigned long totalElapsedTime = 0;    // ยอดสะสมเวลาที่บวกช่วงที่กำลังวิดพื้นจริง (ไม่นับรวมตอนหยุดพักชั่วคราว)
unsigned long lastTimerUpdate = 0;     // แสตมป์ความถี่การอัปเดตตัวเลขหลักวินาทีขึ้นแสดงบนหน้าจอ OLED

// ตัวแปรควบคุมหน้าจอแสดงผลสำรอง (โหมดดูเวลาและหน้าจอล็อกพิกัดตั้งค่าเซนเซอร์)
// 🎯 [NEW v1.5.4] เพิ่ม DISPLAY_REST_TIME เข้าไปในระบบเมนูล็อกหน้าจอ
enum TimerDisplayMode { DISPLAY_NORMAL, DISPLAY_WORKOUT_TM, DISPLAY_SYSTEM_UPTM, DISPLAY_THRESH_DOWN, DISPLAY_THRESH_UP, DISPLAY_REST_TIME };
TimerDisplayMode currentDisplayMode = DISPLAY_NORMAL; 

unsigned long timerPressStartTime = 0; // ตัวแปรเวลาจับจังหวะการกดปล่อยปุ่มสลับโหมดหน้าจอ
bool timerButtonPressed = false;       // แฟล็กเก็บสภาวะแท้จริงของการกดปุ่มโหมดตัวจับเวลา

bool isEEPROMError = false;     // แฟล็กตรวจวัดความผิดพลาดของชิปความจำภายนอกหลุดหรือเสียหาย

// โครงสร้างระบบสถาปัตยกรรมทำงานคิวเสียงบัซเซอร์ (Buzzer Queue แบบ Non-Blocking ไม่หน่วงลูป)
struct BeepJob { int frequency; int duration; }; 
BeepJob beepQueue[4];           // ช่องเก็บคิวกล่องสัญญาณเสียงจุสูงสุด 4 คิวงาน
int queueHead = 0;              // ดัชนีตำแหน่งหัวคิวงานที่จะดึงออกไปขับเสียง
int queueTail = 0;              // ดัชนีตำแหน่งท้ายคิวงานที่จะเพิ่มงานเข้ามาต่อท้าย
int queueCount = 0;             // ตัวเลขยอดรวมงานคิวเสียงที่คงค้างอยู่ ณ ปัจจุบัน
unsigned long buzzerEndTime = 0; // ขีดจำกัดเวลาแสตมป์ที่จะหมดจังหวะความถี่เสียงรอบนั้น ๆ
bool isBuzzerActive = false;     // แฟล็กเช็คสถานะการจ่ายความถี่ออกขาลำโพง

AsyncWebServer server(80);      // ประกาศตัวแปรตั้งเซิร์ฟเวอร์เปิดพอร์ตเครือข่าย HTTP มาตรฐานพอร์ต 80
DNSServer dns;                  // ตัวแปรเซิร์ฟเวอร์กระจายชื่อโดเมนหลักระบบเครือข่ายจำลองภายใน

// ฟังก์ชันป้อนส่งงานเสียงบี๊บเข้าไปต่อแถวรอคิวทำงาน
void triggerBeep(int frequency, int duration_ms) {
  if (queueCount < 4) {         
    beepQueue[queueTail] = {frequency, duration_ms}; 
    queueTail = (queueTail + 1) % 4; 
    queueCount++;               
  }
}

// ฟังก์ชันหลักที่วนตรวจเช็คงานคิวเสียงแบบไหลตามเวลาจริง โดยไม่มีคำสั่ง delay() ขวางลูป
void checkBuzzer() {
  if (isBuzzerActive && millis() >= buzzerEndTime) { 
    noTone(BUZZER_PIN);         
    isBuzzerActive = false;     
  }
  if (!isBuzzerActive && queueCount > 0) {
    BeepJob job = beepQueue[queueHead]; 
    queueHead = (queueHead + 1) % 4;   
    queueCount--;               
    tone(BUZZER_PIN, job.frequency); 
    buzzerEndTime = millis() + job.duration; 
    isBuzzerActive = true;      
  }
}

// ------------------------------------------------------------------------------------------
// ฟังก์ชันอ่าน/เขียนชิปหน่วยความจำถาวร EEPROM I2C (ขนาดข้อมูลเลขเต็มคละบิต 32 บิต)
// ------------------------------------------------------------------------------------------
bool writeEEPROM_Int(unsigned int eeaddress, int data) {
  Wire.beginTransmission(EEPROM_I2C_ADDR);      
  Wire.write((int)(eeaddress >> 8));            // ส่งไบต์บนของ Address ชิปหน่วยความจำ
  Wire.write((int)(eeaddress & 0xFF));          // ส่งไบต์ล่างของ Address ชิปหน่วยความจำ
  Wire.write((data >> 24) & 0xFF);              // แยกบิตไบต์ที่ 4 ลงชิปความจำ
  Wire.write((data >> 16) & 0xFF);              // แยกบิตไบต์ที่ 3 ลงชิปความจำ
  Wire.write((data >> 8) & 0xFF);               // แยกบิตไบต์ที่ 2 ลงชิปความจำ
  Wire.write(data & 0xFF);                      // แยกบิตไบต์ที่ 1 ลงชิปความจำ
  byte i2c_error = Wire.endTransmission();      
  delay(5);                                     // เว้นจังหวะให้ชิปภายในเซฟสถานะวงจรทางเคมี

  if (i2c_error != 0) {                         
    isEEPROMError = true;                       
    return false;                               
  }
  isEEPROMError = false;                        
  return true;                                  
}

int readEEPROM_Int(unsigned int eeaddress) {
  int rdata = 0;                                
  Wire.beginTransmission(EEPROM_I2C_ADDR);      
  Wire.write((int)(eeaddress >> 8));            
  Wire.write((int)(eeaddress & 0xFF));          
  byte i2c_error = Wire.endTransmission();      
  
  if (i2c_error != 0) {                         
    isEEPROMError = true;                       
    return 0;                                   
  }

  byte bytesReceived = Wire.requestFrom(EEPROM_I2C_ADDR, 4); 
  if (bytesReceived == 4 && Wire.available() >= 4) { 
    rdata = Wire.read();                        
    rdata = (rdata << 8) | Wire.read();         
    rdata = (rdata << 8) | Wire.read();         
    rdata = (rdata << 8) | Wire.read();         
    isEEPROMError = false;                      
  } else {
    isEEPROMError = true;                       
  }
  return rdata;                                 
}

void writeEEPROM_Float(unsigned int eeaddress, float data) {
  int scaledData = (int)(data * 10.0f);         // แปลงค่าทศนิยมให้เป็นเลขจำนวนเต็มเพื่อรักษารูปแบบไบต์
  writeEEPROM_Int(eeaddress, scaledData);
}

float readEEPROM_Float(unsigned int eeaddress) {
  int rawData = readEEPROM_Int(eeaddress);
  if(rawData <= 0) return 70.0f;                // คืนค่าน้ำหนักมาตรฐานกรณีข้อมูลว่างเปล่าหรือเป็นศูนย์
  return (float)rawData / 10.0f;                // แปลงสเกลกลับเป็นเลขทศนิยมแท้จริง 1 ตำแหน่ง
}

// ==========================================================================================

// ฟังก์ชันจัดรูปแบบคำนวณวินาทีสะสมแปลงออกเป็นข้อความสตริงตัดแบ่งรอบ ชั่วโมง:นาที:วินาที
String formatTimeToString(unsigned long totalSecs) {
  int h = totalSecs / 3600;                     
  int m = (totalSecs % 3600) / 60;              
  int s = totalSecs % 60;                       
  char buf[10];                                 
  sprintf(buf, "%02d:%02d:%02d", h, m, s);      
  return String(buf);                           
}

// ฟังก์ชันสืบค้นเวลาสะสมการวิดพื้น ณ วินาทีล่าสุด
String getWorkoutTimeString() {
  unsigned long currentDuration = totalElapsedTime; 
  if (workoutState == STATE_RUNNING) {          
    currentDuration += (millis() - workoutStartTime); 
  }
  return formatTimeToString(currentDuration / 1000); 
}

// ฟังก์ชันคำนวณหาเวลาเปิดเครื่องทำงานสะสมทั้งหมดตั้งแต่เริ่มจ่ายไฟบอร์ด
String getSystemUptimeString() { 
  return formatTimeToString(millis() / 1000);   
}

// ลอจิกจัดการปุ่มสตาร์ทหยุดระบบการออกกำลังกายชั่วคราว
void triggerStartPause() {
  if (isEEPROMError) return;                    
  if (currentDisplayMode != DISPLAY_NORMAL) {   
    currentDisplayMode = DISPLAY_NORMAL;        // บังคับเด้งกลับหน้าจอกราฟิกหลักทันที
  } 
  else {                                        
    if (workoutState == STATE_IDLE) {           
      workoutState = STATE_RUNNING;             
      workoutStartTime = millis();              
    } 
    else if (workoutState == STATE_RUNNING) {   
      totalElapsedTime += (millis() - workoutStartTime); 
      workoutState = STATE_IDLE;                
    } 
  }
}

// ฟังก์ชันล้างค่าตัวแปรเคลียร์สถิติเพื่อเริ่มต้นนับครั้งรอบใหม่
void triggerReset() {
  count = 0; totalCount = 0; currentSet = 1; caloriesBurned = 0.0; totalElapsedTime = 0; 
  isDown = false; lastCountTime = 0;            
  currentDisplayMode = DISPLAY_NORMAL;          
  workoutState = STATE_IDLE;                    
}

// ซอร์สโค้ดหน้าตาโครงสร้างเอกสารเว็บ HTML หน้าเพจจัดเก็บสถิติเรียลไทม์ผ่านมือถือ
String getHTML() {
  String html = "<!DOCTYPE html><html lang='th'><head>"; 
  html += "<meta name='viewport' content='width=device-width, initial-scale=1' charset='utf-8'>"; 
  html += "<style>";                             
  html += "body { font-family: -apple-system, sans-serif; background: #0f172a; color: #f8fafc; margin: 0; display: flex; justify-content: center; padding-top: 20px; padding-bottom: 40px; }";
  html += ".container { width: 95%; max-width: 450px; text-align: center; }";
  html += "h1 { color: #22d3ee; font-size: 20px; letter-spacing: 1px; margin-bottom: 20px; opacity: 0.8; }";
  html += ".main-box { background: linear-gradient(135deg, #064e3b 0%, #065f46 100%); padding: 25px; border-radius: 24px; border: 1px solid #10b981; margin-bottom: 15px; box-shadow: 0 10px 15px rgba(0,0,0,0.3); }";
  html += ".total-label { font-size: 16px; color: #a7f3d0; text-transform: uppercase; margin-bottom: 5px; font-weight: bold; }";
  html += ".total-value { font-size: 90px; font-weight: 900; color: #fff; line-height: 1; }";
  html += ".control-group { display: flex; gap: 12px; margin-bottom: 15px; }";
  html += ".btn { flex: 1; border: none; padding: 18px; font-size: 18px; font-weight: bold; border-radius: 18px; cursor: pointer; transition: all 0.1s ease; color: #fff; text-transform: uppercase; box-shadow: 0 4px 6px rgba(0,0,0,0.15); }";
  html += ".btn-start { background: #0284c7; border: 1px solid #38bdf8; }";       
  html += ".btn-start.running { background: #d97706; border: 1px solid #fbbf24; }"; 
  html += ".btn-reset { background: #dc2626; border: 1px solid #f87171; }";         
  html += ".stat-card { background: #1e293b; padding: 20px; border-radius: 20px; border: 1px solid #334155; margin-bottom: 15px; }";
  html += ".stat-label { font-size: 16px; color: #94a3b8; text-transform: uppercase; margin-bottom: 8px; font-weight: bold; }";
  html += ".stat-value { font-size: 54px; font-weight: 800; color: #f1f5f9; line-height: 1.1; }";
  html += ".accent-blue { color: #38bdf8; }"; html += ".accent-yellow { color: #fbbf24; }";
  html += ".accent-rose { color: #f43f5e; }"; html += ".accent-emerald { color: #34d399; }"; 
  html += ".accent-purple { color: #a855f7; }"; 
  html += ".error-banner { background: #7f1d1d; border: 2px solid #ef4444; color: #fecaca; padding: 15px; border-radius: 18px; margin-bottom: 15px; font-weight: bold; display: none; }";
  html += "</style>";
  html += "<script>";                             
  html += "function sendCmd(path) { fetch(path); }"; 
  html += "function updateStats() {";            
  html += "  fetch('/data').then(res => res.json()).then(data => {"; 
  html += "    var errBanner = document.getElementById('errBanner');"; 
  html += "    if(data.eeErr == 1) { errBanner.style.display = 'block'; } else { errBanner.style.display = 'none'; }"; 
  html += "    document.getElementById('totalCount').innerText = data.total;";
  html += "    document.getElementById('currentSet').innerHTML = data.cSet + ' <span style=\"font-size:24px; color:#64748b;\">/</span> ' + data.tSet;";
  html += "    document.getElementById('repsInSet').innerHTML = data.count + ' <span style=\"font-size:24px; color:#64748b;\">/</span> ' + data.target;";
  html += "    document.getElementById('calories').innerText = data.calories.toFixed(1);";
  html += "    document.getElementById('workoutTime').innerText = data.wTime;"; 
  html += "    document.getElementById('systemUptime').innerText = data.uTime;";
  html += "    var btn = document.getElementById('btnStart');";
  html += "    if(data.state == 1) { btn.innerText = 'PAUSE'; btn.className = 'btn btn-start running'; }"; 
  html += "    else { btn.innerText = 'START'; btn.className = 'btn btn-start'; }"; 
  html += "  });";
  html += "}";
  html += "setInterval(updateStats, 1000);";     
  html += "</script>";
  html += "</head><body><div class='container'>"; 
  html += "<h1>PUSH-UP MONITOR</h1>";             
  html += "<div id='errBanner' class='error-banner'>⚠️ HARDWARE ERROR: AT24C256 MEMORY DETACHED (CHECK I2C WIRES)</div>"; 
  html += "<div class='main-box'><div class='total-label'>Total Reps</div><div class='total-value' id='totalCount'>" + String(totalCount) + "</div></div>";
  html += "<div class='control-group'>";
  html += "  <button id='btnStart' class='btn btn-start' onclick='sendCmd(\"/start\")'>START</button>"; 
  html += "  <button class='btn btn-reset' onclick='if(confirm(\"ต้องการรีเซ็ตสถิติทั้งหมดใช่หรือไม่?\")) sendCmd(\"/reset\")'>RESET</button>"; 
  html += "</div>";
  html += "<div class='stat-card' style='border-color: #34d399;'><div class='stat-label' style='color: #a7f3d0;'>Workout Time (Total)</div><div class='stat-value accent-emerald' id='workoutTime'>" + getWorkoutTimeString() + "</div></div>";
  html += "<div class='stat-card' style='border-color: #a855f7;'><div class='stat-label' style='color: #d8b4fe;'>Total Uptime</div><div class='stat-value accent-purple' id='systemUptime'>" + getSystemUptimeString() + "</div></div>";
  html += "<div class='stat-card' style='border-color: #f43f5e;'><div class='stat-label' style='color: #fda4af;'>Calories Burned</div><div class='stat-value accent-rose'><span id='calories'>" + String(caloriesBurned, 1) + "</span> <span style='font-size:20px; color:#94a3b8;'>kcal</span></div></div>";
  html += "<div class='stat-card'><div class='stat-label'>Current Set</div><div class='stat-value accent-blue' id='currentSet'>" + String(currentSet) + " <span style='font-size:24px; color:#64748b;'>/</span> " + String(totalSets) + "</div></div>";
  html += "<div class='stat-card'><div class='stat-label'>Reps in Set</div><div class='stat-value accent-yellow' id='repsInSet'>" + String(count) + " <span style='font-size:24px; color:#64748b;'>/</span> " + String(targetPerSet) + "</div></div>";
  html += "</div></body></html>";
  return html;                                    
}

// ==========================================================================================
// updateDisplay() — ฟังก์ชันคำสั่งหลักสลายบัฟเฟอร์วาดกราฟิกลงบนแผงหน้าจอ OLED
// ==========================================================================================
void updateDisplay() {
  display.clearDisplay();                         // เคลียร์ภาพหน้าจอล้างหน่วยความจำบัฟเฟอร์เดิม
  display.setTextColor(WHITE);                    // เลือกกำหนดสีอักษรขาวสว่างเด่นชัด

  // สภาวะฉุกเฉิน: ระบบตรวจพบลวดสายบัส I2C ชิปความจำถาวรหลุดขาดหายไปจากระบบ
  if (isEEPROMError) {                            
    display.setTextSize(1);                       
    display.setCursor(16, 5);                     
    display.print("!! HARDWARE ERROR !!");        
    display.drawLine(0, 16, 128, 16, WHITE);      
    display.setTextSize(2);                       
    display.setCursor(10, 24);                    
    display.print("AT24C256");                    
    display.setCursor(10, 44);                    
    display.print("DETACHED");                    
    display.display();                            
    return;                                       
  }

  // หน้าจอแสดงผลรองที่ 1: หน้าแสดงรายงานเวลาจับเวลาการออกกำลังกายสะสม (Workout Timer)
  if (currentDisplayMode == DISPLAY_WORKOUT_TM) { 
    display.setTextSize(1); display.setCursor(26, 2); display.print("WORKOUT TIMER"); 
    unsigned long currentDuration = totalElapsedTime; 
    if (workoutState == STATE_RUNNING) { currentDuration += (millis() - workoutStartTime); } 
    unsigned long totalSecs = currentDuration / 1000; 
    int h = totalSecs / 3600; int m = (totalSecs % 3600) / 60; int s = totalSecs % 60; 
    display.setTextSize(2); display.setCursor(16, 22); 
    if (h < 10) display.print("0"); display.print(h); display.print(":"); 
    if (m < 10) display.print("0"); display.print(m); display.print(":"); 
    if (s < 10) display.print("0"); display.print(s); 
    display.setTextSize(1); display.setCursor(10, 52); display.print("[ Press TM to Next ]");
  } 
  // หน้าจอแสดงผลรองที่ 2: หน้าแสดงเวลาเครื่องระบุข้อมูลอัปไทม์ระบบ (Total Uptime)
  else if (currentDisplayMode == DISPLAY_SYSTEM_UPTM) { 
    display.setTextSize(1); display.setCursor(26, 2); display.print("TOTAL UPTIME"); 
    unsigned long totalSecs = millis() / 1000;    
    int h = totalSecs / 3600; int m = (totalSecs % 3600) / 60; int s = totalSecs % 60; 
    display.setTextSize(2); display.setCursor(16, 22); 
    if (h < 10) display.print("0"); display.print(h); display.print(":"); 
    if (m < 10) display.print("0"); display.print(m); display.print(":"); 
    if (s < 10) display.print("0"); display.print(s); 
    display.setTextSize(1); display.setCursor(10, 52); display.print("[ Press TM to Next ]");
  }
  // หน้าจอตั้งค่ารองที่ 3: โหมดหมวดตั้งล็อคขอบเขตระยะก้มวิดพื้นสุด (Set Threshold Down)
  else if (currentDisplayMode == DISPLAY_THRESH_DOWN) { 
    display.setTextSize(1); display.setCursor(24, 2); display.print("SET DOWN DIS."); 
    display.setTextSize(3); display.setCursor(35, 16); display.print(threshDown); 
    display.setTextSize(1); display.setCursor(82, 30); display.print("cm"); 
    display.setTextSize(1); display.setCursor(31, 46); display.print("Press START"); 
  }
  // หน้าจอตั้งค่ารองที่ 4: โหมดหมวดตั้งล็อคขอบเขตระยะดันตัวยกสูงขึ้นสุด (Set Threshold Up)
  else if (currentDisplayMode == DISPLAY_THRESH_UP) { 
    display.setTextSize(1); display.setCursor(30, 2); display.print("SET UP DIS."); 
    display.setTextSize(3); display.setCursor(35, 16); display.print(threshUp); 
    display.setTextSize(1); display.setCursor(82, 30); display.print("cm"); 
    display.setTextSize(1); display.setCursor(31, 46); display.print("Press START"); 
  }
  // 🎯 [NEW v1.5.4] หน้าจอตั้งค่ารองที่ 5: โหมดตั้งค่าเวลาพักระหว่างเซ็ต (Set Rest Duration)
  else if (currentDisplayMode == DISPLAY_REST_TIME) { 
    display.setTextSize(1); display.setCursor(22, 2); display.print("SET REST TIME"); 
    display.setTextSize(3); display.setCursor(35, 16); display.print(restDurationSec); 
    display.setTextSize(1); display.setCursor(82, 30); display.print("sec"); 
    display.setTextSize(1); display.setCursor(31, 46); display.print("Press START"); 
  }
  // หน้าจอกราฟิกการทำงานปกติ (DISPLAY_NORMAL)
  else if (currentDisplayMode == DISPLAY_NORMAL) {
    // สถานะวิดพื้นเสร็จสิ้นครบเป้าเซ็ตทั้งหมดแล้ว (STATE_COMPLETE)
    if (workoutState == STATE_COMPLETE) {           
      display.setTextSize(1); display.setCursor(0, 0); display.print("TOTAL REPS"); 
      display.setTextSize(2); display.setCursor(0, 9); display.print(totalCount); display.print(" reps"); 
      display.drawLine(0, 29, 128, 29, WHITE);      
      display.setTextSize(1); display.setCursor(0, 33); display.print("CALORIES BURNED"); 
      display.setTextSize(2); display.setCursor(0, 42); display.print(caloriesBurned, 1); display.print(" kcal"); 
    } 
    // สถานะพักเหนื่อยนับถอยหลังช่วงจังหวะเปลี่ยนเซ็ต (STATE_RESTING)
    else if (workoutState == STATE_RESTING) {      
      unsigned long elapsed = millis() - restStartTime; 
      // 🎯 [NEW v1.5.4] คำนวณเวลานับถอยหลังโดยอ้างอิงจากตัวแปร restDurationSec แทนค่าคงที่เดิม
      int countdown = (restDurationSec) - (elapsed / 1000); 
      if (countdown < 0) countdown = 0;              
      display.setTextSize(1); display.setCursor(0, 0); display.print("-- REST "); display.print(countdown); display.print("s... --"); 
      display.drawLine(0, 10, 128, 10, WHITE);      
      display.setTextSize(1); display.setCursor(0, 15); display.print("REPS:"); 
      display.setTextSize(2); display.setCursor(36, 14); display.print(totalCount); 
      display.setTextSize(1); display.setCursor(0, 39); display.print("KCAL:"); 
      display.setTextSize(2); display.setCursor(36, 35); display.print(caloriesBurned, 1); 
    } 
    // สถานะสแตนด์บายรอเล่น หรือกำลังทำการวิดพื้นอยู่จริง
    else {                                        
      display.setTextSize(2); display.setCursor(0, 0); 
      display.print("R:"); display.print(targetPerSet); 
      display.setCursor(55, 0);                     
      display.print("S:"); display.print(currentSet); display.print("/"); display.print(totalSets); 
      display.drawLine(0, 17, 128, 17, WHITE);      
      
      // เครื่องอยู่ในสถานะพร้อมทำงาน แต่อยู่ในช่วงพักนิ่งสแตนด์บายรอ (STATE_IDLE)
      if (workoutState == STATE_IDLE) {             
        display.setTextSize(1); display.setCursor(34, 19); display.print("- READY -"); 
        
        // แสดงคำว่า Press START ใต้ตัวเลขในหน้าสแตนด์บายหลัก
        display.setTextSize(1); display.setCursor(31, 55); display.print("Press START"); 
        
        int digits = (totalCount < 10) ? 1 : (totalCount < 100) ? 2 : 3; 
        int cx = (128 - digits * 18) / 2; display.setTextSize(3); display.setCursor(cx, 32); display.print(totalCount); 
      } 
      // เครื่องกำลังอยู่ในขั้นตอนตรวจวัดนับจำนวนจริงช่วงกำลังวิดพื้น (STATE_RUNNING)
      else {                                      
        display.setTextSize(1); display.setCursor(0, 20); display.print("PROGRESS: "); display.print(count); display.print(" / "); display.print(targetPerSet); 
        int digits = (count < 10) ? 1 : 2;          
        int cx = (128 - digits * 18) / 2; 
        display.setTextSize(3); 
        display.setCursor(cx, 34); 
        display.print(count); 
      }
    }
  }
  
  display.display();                             // ปล่อยส่งบัฟเฟอร์ภาพวาดทั้งหมดวิ่งกระแทกออกหน้าจอ
}

// ฟังก์ชันเก็บรวบรวมตัวอย่างคลื่นคลื่นเสียงความถี่สะท้อนหาค่าเฉลี่ยตัวกรองสัญญาณรบกวน (Median-like Filter)
long getDistance() {
  long samples[3];                                
  for (int i = 0; i < 3; i++) {                   
    digitalWrite(TRIG_PIN, LOW); delayMicroseconds(2);   
    digitalWrite(TRIG_PIN, HIGH); delayMicroseconds(10); 
    digitalWrite(TRIG_PIN, LOW);                         
    long duration = pulseIn(ECHO_PIN, HIGH, 6000);       // จำกัดเพดานเวลา Timeout ป้องกันอาการค้างลูปนิ่ง
    if (duration == 0) samples[i] = -1;                  
    else samples[i] = (duration / 2) / 29.1;             
    delayMicroseconds(100);                              
  }
  if (samples[0] == -1 && samples[1] == -1 && samples[2] == -1) return -1; 
  // เรียงลำดับคัดแยกจากน้อยไปหามากเพื่อสลัดค่ารบกวนกระโดดทิ้งไป
  for (int i = 0; i < 2; i++) {
    for (int j = i + 1; j < 3; j++) {
      if (samples[i] > samples[j]) { long temp = samples[i]; samples[i] = samples[j]; samples[j] = temp; } 
    }
  }
  return (samples[1] != -1) ? samples[1] : ((samples[2] != -1) ? samples[2] : samples[0]);
}

// โหมดขั้นตอนการเข้าถึงหน้าเมนูลับปรับแก้น้ำหนักตัวผู้เล่นจริง (Weight Config Mode)
void enterWeightConfigMode() {
  triggerBeep(2000, 100); delay(150); triggerBeep(2000, 100); 
  bool inConfig = true; unsigned long buttonHoldTime = millis(); 
  while (inConfig) {                              
    checkBuzzer(); display.clearDisplay(); display.setTextColor(WHITE); 
    display.setTextSize(1); display.setCursor(15, 5); display.print("WEIGHT SETTING"); 
    display.drawLine(0, 15, 128, 15, WHITE);     
    display.setTextSize(3); display.setCursor(20, 23); display.print(bodyWeight, 1); 
    display.setTextSize(2); display.print(" kg"); 
    display.setTextSize(1); display.setCursor(5, 54); display.print("TG(+)|SET(-)|ST(OK)"); 
    display.display();                            

    if (digitalRead(BTN_TARGET) == LOW && (millis() - buttonHoldTime) > 150) { 
      bodyWeight += 0.5f; if (bodyWeight > 150.0f) bodyWeight = 30.0f; triggerBeep(2500, 20); buttonHoldTime = millis(); 
    }
    if (digitalRead(BTN_SET) == LOW && (millis() - buttonHoldTime) > 150) {    
      bodyWeight -= 0.5f; if (bodyWeight < 30.0f) bodyWeight = 150.0f; triggerBeep(2500, 20); buttonHoldTime = millis(); 
    }
    if (digitalRead(BTN_START) == LOW && (millis() - buttonHoldTime) > 400) {  
      writeEEPROM_Float(ADDR_WEIGHT, bodyWeight); // เขียนบันทึกลงหน่วยความจำถาวรหลังกดตกลง
      if (!isEEPROMError) { triggerBeep(2000, 300); inConfig = false; } 
      buttonHoldTime = millis();                  
    }
    delay(10);                                    
  }
}

// ==========================================================================================
void setup() {
  Serial.begin(115200);                           // เปิดระบบสื่อสารอนุกรมความเร็ว 115200 bps
  pinMode(TRIG_PIN, OUTPUT); pinMode(ECHO_PIN, INPUT); pinMode(BUZZER_PIN, OUTPUT); 
  pinMode(BTN_TARGET, INPUT); pinMode(BTN_SET, INPUT); pinMode(BTN_RESET, INPUT);  
  pinMode(BTN_START, INPUT); pinMode(BTN_TIMER, INPUT); pinMode(SWITCH_MODE, INPUT_PULLUP); 

  Wire.begin();                                   // ปลุกระบบบัสการสื่อสาร I2C หลักเครื่อง
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { for(;;); } // ล็อกค้างกรณีไม่เจอจอแสดงผลเพื่อป้องกันโค้ดพัง

  // แสดงผลหน้าต้อนรับแรกเริ่มพร้อมเวอร์ชันเฟิร์มแวร์ระบุรายละเอียดชัดเจน
  display.clearDisplay(); display.setTextColor(WHITE); display.setTextSize(2); 
  display.setCursor(10, 5); display.print("PUSH-UP"); display.setCursor(10, 22); display.print("COUNTER"); 
  display.drawLine(0, 40, 128, 40, WHITE); display.setTextSize(1); 
  display.setCursor(0, 45); display.print("FW: "); display.print(FW_VERSION); 
  display.setCursor(0, 55); display.print("Date: "); display.print(FW_DATE); display.display(); 
  delay(2000);                                    

  // โหลดค่าพารามิเตอร์เริ่มต้นจากชิปความจำนอกขึ้นมาฝังในระบบ
  targetPerSet   = readEEPROM_Int(ADDR_REPS);       
  totalSets      = readEEPROM_Int(ADDR_SETS);       
  threshDown     = readEEPROM_Int(ADDR_TH_DOWN);    
  threshUp       = readEEPROM_Int(ADDR_TH_UP);      
  bodyWeight     = readEEPROM_Float(ADDR_WEIGHT);   
  restDurationSec = readEEPROM_Int(ADDR_REST_TM); // 🎯 [NEW v1.5.4] อ่านค่าเวลาพักจาก EEPROM

  // ตรวจเช็คตรวจสอบค่าขยะ (Sanity Check) กรณีที่บอร์ดพึ่งแกะกล่องหรือไม่มีข้อมูลบันทึกอยู่เลย
  if (targetPerSet <= 0 || targetPerSet > 99)   targetPerSet = 10; 
  if (totalSets <= 0    || totalSets > 20)      totalSets = 1;     
  if (threshDown <= 0   || threshDown > 50)     threshDown = 15;   
  if (threshUp <= 0     || threshUp > 80)       threshUp = 25;     
  if (bodyWeight <= 20.0f|| bodyWeight > 150.0f)  bodyWeight = 70.0f; 
  if (restDurationSec < 0 || restDurationSec > 60) restDurationSec = 3; // 🎯 ค่าเริ่มต้นกรณีเปิดเครื่องครั้งแรกเป็น 3 วินาที

  isOnlineMode = (digitalRead(SWITCH_MODE) == HIGH); // เช็คตำแหน่งการโยกสวิตช์ก่อนสตาร์ทเริ่มงาน

  if (!isOnlineMode) {                            
    display.clearDisplay(); display.setCursor(10, 25); display.setTextSize(2); display.print("-OFFLINE-"); display.display(); delay(1500); 
  } else {                                        
    display.clearDisplay(); display.setCursor(10, 20); display.setTextSize(1); display.print("Connecting WiFi..."); display.display(); 
    AsyncWiFiManager wifiManager(&server, &dns);  
    wifiManager.setConfigPortalTimeout(30);       // จำกัดเวลาเปิดฮอตสปอตโหมดแก้ไขกรณีหลุดสัญญาณไว้ 30 วินาที
    if (!wifiManager.autoConnect("PushUp-Counter-AP")) { 
      isOnlineMode = false;                       // เด้งลดระดับลงมาทำงาน Offline อัตโนมัติป้องกันเครื่องนิ่งค้าง
      display.clearDisplay(); display.setCursor(10, 25); display.setTextSize(2); display.print("TIMEOUT:"); 
      display.setCursor(10, 42); display.print("OFFLINE"); display.display(); delay(2000); 
    } else {                                      
      display.clearDisplay(); display.setTextSize(1); display.setCursor(15, 10); display.print("WiFi Connected!"); 
      display.setCursor(0, 32); display.setTextSize(2); display.print(WiFi.localIP().toString()); display.display(); delay(4000); 
    }

    // กรณีผ่านการพิสูจน์ทราบตัวตนระบบเน็ตเวิร์กออนไลน์เรียบร้อย ให้จัดการรูทแผนผังหน้าเว็บ
    if (isOnlineMode) {                           
      server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){ request->send(200, "text/html", getHTML()); }); 
      server.on("/start", HTTP_GET, [](AsyncWebServerRequest *request){ triggerStartPause(); triggerBeep(2000, 100); updateDisplay(); request->send(200, "text/plain", "OK"); }); 
      server.on("/reset", HTTP_GET, [](AsyncWebServerRequest *request){ triggerReset(); triggerBeep(2000, 400); updateDisplay(); request->send(200, "text/plain", "OK"); }); 
      server.on("/data", HTTP_GET, [](AsyncWebServerRequest *request){ 
        String json = "{\"total\":" + String(totalCount) + ",\"cSet\":" + String(currentSet) + ",\"tSet\":" + String(totalSets) + ",\"count\":" + String(count) + ",\"target\":"+ String(targetPerSet) + ",\"calories\":" + String(caloriesBurned, 2) + ",\"wTime\":\"" + getWorkoutTimeString() + "\"" + ",\"uTime\":\"" + getSystemUptimeString() + "\"" + ",\"state\":" + String((int)workoutState) + ",\"eeErr\":" + String(isEEPROMError ? 1 : 0) + "}";
        request->send(200, "application/json", json); 
      });
      server.begin();                             // เปิดสวิตช์ระบบเริ่มการทำงานหน้าเว็บหลังบ้าน
    }
  }

  updateDisplay();                                // แสดงภาพกราฟิกหลักรอบเริ่มต้นสแตนด์บาย
}

// ==========================================================================================
void loop() {
  checkBuzzer();                                  // ไหลกระบวนการจัดการคิวงานเสียงลำโพงบัซเซอร์อย่างต่อเนื่อง

  // ลอจิกฉุกเฉินกรณีชิปความจำเสียหาย ล็อกลูปตัดช่องการบันทึกจนกว่าจะเชื่อมสายไฟสำเร็จ
  if (isEEPROMError) {                            
    static unsigned long lastErrUpdate = 0;       
    if (millis() - lastErrUpdate > 1000) {        
      updateDisplay();                            
      lastErrUpdate = millis();                   
    }
    Wire.beginTransmission(EEPROM_I2C_ADDR);      
    Wire.write(0); Wire.write(0);                 
    if (Wire.endTransmission() == 0) { 
      isEEPROMError = false;                      
      updateDisplay();                            
    }
    delay(10);                                   
    return;                                       
  }

  // ระบบกระบวนการทำงานช่วงจังหวะการพักเหนื่อยระหว่างสลับเซ็ต (STATE_RESTING)
  if (workoutState == STATE_RESTING) {            
    unsigned long elapsed = millis() - restStartTime; 
    // 🎯 [NEW v1.5.4] เปลี่ยนเงื่อนไขการหลุดจากช่วงพักให้สัมพันธ์กับตัวแปร restDurationSec คูณ 1000ms
    int countdown = (restDurationSec) - (elapsed / 1000); 
    if (countdown != lastRestCountdown) { lastRestCountdown = countdown; updateDisplay(); } 
    if (elapsed >= ((unsigned long)restDurationSec * 1000)) {            
      currentSet++; count = 0;                    
      workoutState = STATE_RUNNING;               
      workoutStartTime = millis();                
      lastRestCountdown = -1;                     
      triggerBeep(2000, 150); updateDisplay();    
    }
  }

  // 🔒 บล็อกจัดการกดปุ่มเปลี่ยนโหมดหน้าจอแบบเบ็ดเสร็จเด็ดขาด (v1.5.4 Absolute State Transition เพิ่มหน้าจอลำดับที่ 5)
  if (digitalRead(BTN_TIMER) == LOW) {            
    if (!timerButtonPressed) { timerButtonPressed = true; timerPressStartTime = millis(); } 
  }  
  else if (digitalRead(BTN_TIMER) == HIGH && timerButtonPressed) { 
    timerButtonPressed = false;                   
    
    // จัดทิศทางขอบเขตลำดับการข้ามสถานะโหมดหน้าจอทีละขั้น
    if (currentDisplayMode == DISPLAY_NORMAL) { 
      currentDisplayMode = DISPLAY_WORKOUT_TM; 
    } 
    else if (currentDisplayMode == DISPLAY_WORKOUT_TM) { 
      currentDisplayMode = DISPLAY_SYSTEM_UPTM; 
    } 
    else if (currentDisplayMode == DISPLAY_SYSTEM_UPTM) { 
      currentDisplayMode = DISPLAY_THRESH_DOWN; 
    } 
    else if (currentDisplayMode == DISPLAY_THRESH_DOWN) { 
      currentDisplayMode = DISPLAY_THRESH_UP; 
    }    
    else if (currentDisplayMode == DISPLAY_THRESH_UP) { 
      currentDisplayMode = DISPLAY_REST_TIME; // 🎯 ขยับจากหน้าจอ Thresh Up มาที่หน้าจอตั้งเวลาพัก
      Serial.println("MODE -> REST TIME CONFIG");
    }
    else { 
      currentDisplayMode = DISPLAY_NORMAL; 
      Serial.println("MODE -> DISPLAY NORMAL");
    } 
    
    triggerBeep(2000, 100); 
    updateDisplay(); 
    lastDebounceTime = millis(); 
  }

  // ลอจิกจัดการการทำงานของปุ่มกด START
  if (digitalRead(BTN_START) == LOW && (millis() - lastDebounceTime) > 400) { 
    if (currentDisplayMode != DISPLAY_NORMAL) {
      currentDisplayMode = DISPLAY_NORMAL;
    } else {
      triggerStartPause();
    }
    triggerBeep(2000, 100); updateDisplay(); lastDebounceTime = millis(); 
  }

  // 🔒 ล็อกขอบเขตหน้าลูปสำหรับควบคุมตั้งค่าเพิ่มลดระยะขอบเขตล่าง THRESH_DOWN
  if (currentDisplayMode == DISPLAY_THRESH_DOWN) { 
    if (digitalRead(BTN_TARGET) == LOW) {       
      if (!targetBtnActive) { targetBtnActive = true; targetBtnPressStart = millis(); lastRepeatTime = millis(); }
      if (millis() - targetBtnPressStart > 500 && millis() - lastRepeatTime > 150) {  
        threshDown++; if (threshDown > 50) threshDown = 5; updateDisplay(); triggerBeep(2300, 20); lastRepeatTime = millis(); 
      }
    } 
    else if (digitalRead(BTN_TARGET) == HIGH && targetBtnActive) {
      targetBtnActive = false;                  
      if (millis() - targetBtnPressStart <= 500) { threshDown++; if (threshDown > 50) threshDown = 5; triggerBeep(2300, 20); } 
      updateDisplay(); writeEEPROM_Int(ADDR_TH_DOWN, threshDown); // เซฟลงหน่วยความจำตอนปล่อยปุ่มเพื่อยืดอายุชิป
    }

    if (digitalRead(BTN_SET) == LOW) {          
      if (!setBtnActive) { setBtnActive = true; setBtnPressStart = millis(); lastRepeatTime = millis(); }
      if (millis() - setBtnPressStart > 500 && millis() - lastRepeatTime > 150) {  
        threshDown--; if (threshDown < 5) threshDown = 50; updateDisplay(); triggerBeep(2300, 20); lastRepeatTime = millis(); 
      }
    } 
    else if (digitalRead(BTN_SET) == HIGH && setBtnActive) {
      setBtnActive = false;                     
      if (millis() - setBtnPressStart <= 500) { threshDown--; if (threshDown < 5) threshDown = 50; triggerBeep(2300, 20); } 
      updateDisplay(); updateDisplay(); writeEEPROM_Int(ADDR_TH_DOWN, threshDown); 
    }
    return; // ตัดวงจรค้างลูปนี้ไว้เพื่อไม่ให้ไปกวนระบบงานส่วนนับครั้งเซนเซอร์
  }
  
  // 🔒 ล็อกขอบเขตหน้าลูปสำหรับควบคุมตั้งค่าเพิ่มลดระยะขอบเขตบน THRESH_UP
  if (currentDisplayMode == DISPLAY_THRESH_UP) { 
    if (digitalRead(BTN_TARGET) == LOW) {       
      if (!targetBtnActive) { targetBtnActive = true; targetBtnPressStart = millis(); lastRepeatTime = millis(); }
      if (millis() - targetBtnPressStart > 500 && millis() - lastRepeatTime > 150) {  
        threshUp++; if (threshUp > 80) threshUp = 10; updateDisplay(); triggerBeep(2300, 20); lastRepeatTime = millis(); 
      }
    } 
    else if (digitalRead(BTN_TARGET) == HIGH && targetBtnActive) {
      targetBtnActive = false;                  
      if (millis() - targetBtnPressStart <= 500) { threshUp++; if (threshUp > 80) threshUp = 10; triggerBeep(2300, 20); } 
      updateDisplay(); writeEEPROM_Int(ADDR_TH_UP, threshUp); 
    }

    if (digitalRead(BTN_SET) == LOW) {          
      if (!setBtnActive) { setBtnActive = true; setBtnPressStart = millis(); lastRepeatTime = millis(); }
      if (millis() - setBtnPressStart > 500 && millis() - lastRepeatTime > 150) {  
        threshUp--; if (threshUp < 10) threshUp = 80; updateDisplay(); triggerBeep(2300, 20); lastRepeatTime = millis(); 
      }
    } 
    else if (digitalRead(BTN_SET) == HIGH && setBtnActive) {
      setBtnActive = false;                     
      if (millis() - setBtnPressStart <= 500) { threshUp--; if (threshUp < 10) threshUp = 80; triggerBeep(2300, 20); } 
      updateDisplay(); writeEEPROM_Int(ADDR_TH_UP, threshUp); 
    }
    return; 
  }

  // 🔒 [NEW v1.5.4] ล็อกขอบเขตหน้าลูปสำหรับควบคุมตั้งค่าเพิ่มลดเวลาพักระหว่างเซ็ต REST TIME (0-60 วินาที)
  if (currentDisplayMode == DISPLAY_REST_TIME) { 
    if (digitalRead(BTN_TARGET) == LOW) { // ปุ่มเพิ่มค่า (+)      
      if (!targetBtnActive) { targetBtnActive = true; targetBtnPressStart = millis(); lastRepeatTime = millis(); }
      if (millis() - targetBtnPressStart > 500 && millis() - lastRepeatTime > 150) {  
        restDurationSec++; if (restDurationSec > 60) restDurationSec = 0; updateDisplay(); triggerBeep(2300, 20); lastRepeatTime = millis(); 
      }
    } 
    else if (digitalRead(BTN_TARGET) == HIGH && targetBtnActive) {
      targetBtnActive = false;                  
      if (millis() - targetBtnPressStart <= 500) { restDurationSec++; if (restDurationSec > 60) restDurationSec = 0; triggerBeep(2300, 20); } 
      updateDisplay(); writeEEPROM_Int(ADDR_REST_TM, restDurationSec); // เซฟค่าลงชิป EEPROM เมื่อปล่อยปุ่ม
    }

    if (digitalRead(BTN_SET) == LOW) { // ปุ่มลดค่า (-)         
      if (!setBtnActive) { setBtnActive = true; setBtnPressStart = millis(); lastRepeatTime = millis(); }
      if (millis() - setBtnPressStart > 500 && millis() - lastRepeatTime > 150) {  
        restDurationSec--; if (restDurationSec < 0) restDurationSec = 60; updateDisplay(); triggerBeep(2300, 20); lastRepeatTime = millis(); 
      }
    } 
    else if (digitalRead(BTN_SET) == HIGH && setBtnActive) {
      setBtnActive = false;                     
      if (millis() - setBtnPressStart <= 500) { restDurationSec--; if (restDurationSec < 0) restDurationSec = 60; triggerBeep(2300, 20); } 
      updateDisplay(); writeEEPROM_Int(ADDR_REST_TM, restDurationSec); 
    }
    return; // ตัดวงจรค้างลูปนี้ไว้เพื่อไม่ให้ไปกวนระบบงานส่วนเซนเซอร์วัดระยะ
  }

  // อัปเดตเม็ดทรายเวลาขึ้นหน้าจอเฉพาะตอนเปิดโหมดดูเวลารอง ป้องกันปัญหาหน่วงรอบการอ่านเซนเซอร์หลัก
  if (workoutState != STATE_RUNNING && (currentDisplayMode == DISPLAY_WORKOUT_TM || currentDisplayMode == DISPLAY_SYSTEM_UPTM) && (millis() - lastTimerUpdate > 500)) {
    updateDisplay(); lastTimerUpdate = millis();  
  }

  // ลоจิกปรับเปลี่ยนสเกลเป้าหมาย Target / Set บนหน้าจอเมนูหลักปกติช่วงสแตนด์บายนิ่ง
  if (workoutState == STATE_IDLE && currentDisplayMode == DISPLAY_NORMAL) {               
    if (digitalRead(BTN_TARGET) == LOW) {       
      if (!targetBtnActive) { targetBtnActive = true; targetBtnPressStart = millis(); lastRepeatTime = millis(); }
      if (millis() - targetBtnPressStart > 500 && millis() - lastRepeatTime > 200) {  
        targetPerSet--; if (targetPerSet < 1) targetPerSet = 99; updateDisplay(); triggerBeep(2500, 20); lastRepeatTime = millis(); 
      }
    } 
    else if (digitalRead(BTN_TARGET) == HIGH && targetBtnActive) {
      targetBtnActive = false;                  
      if (millis() - targetBtnPressStart <= 500) { targetPerSet++; if (targetPerSet > 99) targetPerSet = 1; updateDisplay(); triggerBeep(2500, 20); } 
      writeEEPROM_Int(ADDR_REPS, targetPerSet); 
    }

    if (digitalRead(BTN_SET) == LOW) {          
      if (!setBtnActive) { setBtnActive = true; setBtnPressStart = millis(); lastRepeatTime = millis(); }
      if (millis() - setBtnPressStart > 500 && millis() - lastRepeatTime > 200) {  
        totalSets--; if (totalSets < 1) totalSets = 20; updateDisplay(); triggerBeep(2500, 20); lastRepeatTime = millis(); 
      }
    } 
    else if (digitalRead(BTN_SET) == HIGH && setBtnActive) {
      setBtnActive = false;                     
      if (millis() - setBtnPressStart <= 500) { totalSets++; if (totalSets > 20) totalSets = 1; updateDisplay(); triggerBeep(2500, 20); } 
      writeEEPROM_Int(ADDR_SETS, totalSets);    
    }
  }

  // ส่วนของการจัดการกดปุ่ม RESET ค้างเพื่อกระโดดเข้าหน้าจอลับสำหรับตั้งค่าน้ำหนักตัว
  if (workoutState == STATE_IDLE || workoutState == STATE_COMPLETE) { 
    if (digitalRead(BTN_RESET) == LOW) {          
      if (!resetButtonPressed) { resetButtonPressed = true; resetPressStartTime = millis(); } 
      if (resetButtonPressed && (millis() - resetPressStartTime > 2000)) { 
        resetButtonPressed = false;               
        enterWeightConfigMode();                  
        updateDisplay();                          
        lastDebounceTime = millis();              
      }
    } else if (digitalRead(BTN_RESET) == HIGH && resetButtonPressed) { 
      resetButtonPressed = false;                 
      if ((millis() - resetPressStartTime) < 2000 && (millis() - lastDebounceTime) > 500) { 
        triggerReset();                           
        triggerBeep(2000, 400); updateDisplay();  
        lastDebounceTime = millis();              
      }
    }
  }

  // 📐 โครงข่ายกลไกประมวลผลเซนเซอร์วัดระยะทางเพื่อแปลผลนับคะแนนจำนวนการวิดพื้นจริง
  if (workoutState == STATE_RUNNING && currentDisplayMode == DISPLAY_NORMAL && (millis() - lastMeasureTime > 80)) { 
    long distance = getDistance();                
    lastMeasureTime = millis();                   
    if (distance > 2 && distance < 80) {          
      // จังหวะก้มลง: ถ้าระยะทางน้อยกว่าขีดจำกัดล่าง และยังไม่เกิดแฟล็กก้มตัวลงไปก่อนหน้า
      if (distance < threshDown && !isDown && (millis() - lastCountTime > COUNT_COOLDOWN_MS)) { 
        isDown = true;                            
      }
      // จังหวะดันขึ้นสุด: ถ้าระยะทางยืดออกห่างเกินขีดเกณฑ์บน และตัวแปรยืนยันว่าเคยผ่านการก้มมาก่อนหน้า
      if (distance > threshUp && isDown && (millis() - lastCountTime > COUNT_COOLDOWN_MS)) {
        isDown = false;                           
        lastCountTime = millis();                 
        count++; totalCount++;                    
        caloriesBurned += bodyWeight * 0.0031f;   // คำนวณอัตราเผาผลาญพลังงานตามสเกลน้ำหนักจริงสะสม

        // ตรวจเช็คกรณีวิดพื้นครบจำนวนครั้งยอดเป้าหมายประจำเซ็ตนั้น ๆ แล้ว
        if (count >= targetPerSet) {              
          totalElapsedTime += (millis() - workoutStartTime); 
          if (currentSet < totalSets) {           
            triggerBeep(2000, 150);               
            restStartTime = millis();             
            workoutState = STATE_RESTING;         // เข้าสู่โหมดสภาวะพักผ่อนระหว่างรอบเซ็ต
          } else {                                
            triggerBeep(2000, 500);               
            workoutState = STATE_COMPLETE;        // ปิดจ๊อบออกกำลังกายครบตามเป้าทั้งหมดอย่างสมบูรณ์
          }
        } else {                                  
          triggerBeep(2700, 80);                  // ยิงเสียงสั้นยืนยันการนับจำนวนครั้งผ่านสำเร็จ 1 ครั้ง
        }
        updateDisplay();                          
      }
    }
  }
}