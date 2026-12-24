// Instax Wide 300 remote countdown shutter
// Copyright (C) 2026 hy200104
// SPDX-License-Identifier: GPL-3.0-only
// This program is free software: you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation, version 3.

#include <Servo.h>

// ===== 引脚 =====
const uint8_t SERVO_PIN    = 9;   // MG90S 信号线（橙）
const uint8_t REMOTE_PIN   = 2;   // 433MHz 接收模块 D0 输出脚
const uint8_t BLUE_LED_PIN = 3;   // 蓝色电源/就绪灯
const uint8_t GREEN_LED_PIN= 4;   // 绿色快门灯

// ===== 遥控信号电平 =====
// 多数 433M 接收模块按下时输出高电平；如果你的模块是低电平触发，改成 false
const bool REMOTE_ACTIVE_HIGH = true;

// ===== 角度与时间 =====
const int  REST_ANGLE   = 0;          // 待机角度（舵臂离开快门）
const int  PRESS_ANGLE  = 25;         // 按压角度，从小往大调
const unsigned long COUNTDOWN_MS        = 5000;  // 倒计时时长：5 秒
const unsigned long FAST_BLINK_WINDOW_MS = 2000; // 倒计时最后 2 秒开始快闪
const unsigned long SLOW_BLINK_HALF_MS  = 500;   // 慢闪半周期
const unsigned long FAST_BLINK_HALF_MS  = 150;   // 快闪半周期
const unsigned long PRESS_HOLD_MS       = 200;   // 按下快门保持时间
const unsigned long SETTLE_MS           = 300;   // 回位后等舵机停稳的时间

Servo shutter;

enum Mode { READY, COUNTING, SHOOTING, FAULT };
Mode mode = READY;
unsigned long modeStart = 0;
bool lastKey = false;                 // 上一次扫描到的按键状态（已消抖）

void setLeds(bool blueOn, bool greenOn) {
  digitalWrite(BLUE_LED_PIN,  blueOn  ? HIGH : LOW);
  digitalWrite(GREEN_LED_PIN, greenOn ? HIGH : LOW);
}

bool keyDown() {
  int level = digitalRead(REMOTE_PIN);
  return REMOTE_ACTIVE_HIGH ? (level == HIGH) : (level == LOW);
}

// 返回 true 表示检测到一次“按下”边沿（按下瞬间触发一次，长按不重复）
bool keyPressed() {
  bool now = keyDown();
  if (now && !lastKey) {
    delay(20);                        // 简单消抖
    now = keyDown();
  }
  bool pressed = now && !lastKey;
  lastKey = now;
  return pressed;
}

void beginCountdown() {
  mode = COUNTING;
  modeStart = millis();
  setLeds(false, true);               // 蓝灯灭，绿灯亮
  Serial.println("Countdown started. Press again to cancel.");
}

void cancelCountdown() {
  mode = READY;
  setLeds(true, false);               // 回到就绪：蓝灯亮，绿灯灭
  Serial.println("Countdown cancelled.");
}

// 按下快门并让舵机回到待机角度；返回 true 表示“已复位”
bool shoot() {
  mode = SHOOTING;
  setLeds(false, true);               // 蓝灯灭，绿灯亮（拍摄中）

  shutter.attach(SERVO_PIN);
  if (!shutter.attached()) {
    setLeds(false, false);
    Serial.println("ERROR: servo not attached. Both LEDs off.");
    return false;
  }

  delay(100);
  shutter.write(PRESS_ANGLE);         // 按下快门
  delay(PRESS_HOLD_MS);
  shutter.write(REST_ANGLE);          // 让舵机复位到待机角度
  delay(SETTLE_MS);

  // 软件回读确认舵机已回到待机角度且仍处于连接状态
  bool resetOk = shutter.attached() && (shutter.read() == REST_ANGLE);
  shutter.detach();                   // 断电免得舵机持续嗡嗡响、发热
  if (!resetOk) {
    setLeds(false, false);            // 拍摄完电机没有复位：两个灯都不亮
    Serial.println("ERROR: motor did not reset. Both LEDs off. Power-cycle to recover.");
    return false;
  }
  return true;
}

void setup() {
  pinMode(REMOTE_PIN, INPUT);         // 接收模块输出脚，不用上拉
  pinMode(BLUE_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  setLeds(false, false);

  // 上电先让舵机回到待机角度再断电
  shutter.attach(SERVO_PIN);
  shutter.write(REST_ANGLE);
  delay(SETTLE_MS);
  shutter.detach();

  setLeds(true, false);               // 上电就绪：蓝灯亮，绿灯灭

  Serial.begin(9600);
  Serial.println("Ready. Blue LED on. Press remote key to start countdown, press again to cancel.");
}

void updateCountdownLeds() {
  unsigned long elapsed = millis() - modeStart;
  unsigned long remain  = COUNTDOWN_MS - elapsed;
  bool on;
  if (remain <= FAST_BLINK_WINDOW_MS) {
    on = ((elapsed / FAST_BLINK_HALF_MS) % 2) == 0;   // 最后 2 秒快闪
  } else {
    on = ((elapsed / SLOW_BLINK_HALF_MS) % 2) == 0;   // 前面慢闪
  }
  setLeds(false, on);                 // 蓝灯始终灭，绿灯闪
}

void loop() {
  bool pressed = keyPressed();

  if (mode == FAULT) {                // 故障锁存：两灯全灭，重新上电恢复
    setLeds(false, false);
    return;
  }

  if (mode == READY) {
    if (pressed) beginCountdown();
    return;
  }

  if (mode == COUNTING) {
    if (pressed) {                    // 还没拍之前再按一下 = 取消
      cancelCountdown();
      return;
    }
    if (millis() - modeStart >= COUNTDOWN_MS) {
      if (shoot()) {
        mode = READY;
        setLeds(true, false);         // 拍摄完成且已复位：回到就绪，蓝灯亮
        Serial.println("Shot. Motor reset. Ready again.");
      } else {
        mode = FAULT;                 // 没复位：两灯全灭并锁存
        setLeds(false, false);
      }
      return;
    }
    updateCountdownLeds();
  }
}
