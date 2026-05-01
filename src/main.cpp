#include <M5Core2.h>
#include <Wire.h>
#include <BleMouse.h>
#include "M5UnitPbHub.h"

// 初始化 BLE 鼠标 (设备名称, 制造商, 电量百分比)
BleMouse bleMouse("XREAL Air Mouse", "M5Stack", 100);

// PbHub 設定
M5UnitPbHub pbhub;
#define BUTTON_CHANNEL 0 // Dual Button 连接至 CH0

// 灵敏度与手感设置
// 因为每 10ms (0.01s) 读取一次，直接将原本的增益系数乘好，减少浮点运算
const float gainX = 25.0 * 0.01; 
const float gainY = 15.0 * 0.01; 
const int deadzone = 2; // 摇晃死区，过滤手抖

// 校准用的零偏值
float gyroOffsetZ = 0.0;
float gyroOffsetY = 0.0;

// AR 离合器状态（防手腕扭曲）
bool isClutchActive = false; 

void setup() {
    M5.begin();
    M5.IMU.Init();
    
    // 初始化 PbHub
    if (!pbhub.begin(&Wire, UNIT_PBHUB_I2C_ADDR, 32, 33, 400000U)) {
        M5.Lcd.setCursor(0, 50);
        M5.Lcd.println("PbHub not found!");
        while (1) delay(1);
    }

    M5.Lcd.clear(BLACK);
    M5.Lcd.setTextColor(WHITE, BLACK);
    M5.Lcd.setTextSize(2);
    M5.Lcd.setCursor(10, 10);
    M5.Lcd.println("Calibrating IMU...");
    M5.Lcd.println("Do not move!");

    // 陀螺仪零点校准
    float gx, gy, gz;
    int calibrationSamples = 100;
    for (int i = 0; i < calibrationSamples; i++) {
        M5.IMU.getGyroData(&gx, &gy, &gz);
        gyroOffsetZ += gz;
        gyroOffsetY += gy;
        delay(10);
    }
    gyroOffsetZ /= calibrationSamples;
    gyroOffsetY /= calibrationSamples;

    // 启动蓝牙鼠标服务
    bleMouse.begin();

    M5.Lcd.clear(BLACK);
    M5.Lcd.setCursor(10, 10);
    M5.Lcd.println("XREAL Mouse Ready!");
    M5.Lcd.setTextSize(1);
    M5.Lcd.setCursor(10, 40);
    M5.Lcd.println("Waiting for Bluetooth connection...");
}

void loop() {
    M5.update(); // 更新 M5 按键与屏幕触摸状态

    // 只有在蓝牙连接 XREAL/手机 时才发送数据
    if (bleMouse.isConnected()) {
        
        // 1. 读取 PbHub 的物理按键状态
        int btnLeft_state = pbhub.digitalRead(BUTTON_CHANNEL, 0); // 红按钮（左键：确认/点击）
        int btnRight_state = pbhub.digitalRead(BUTTON_CHANNEL, 1); // 青按钮（右键：在 Android/XREAL 中通常映射为"返回"）

        // 左键逻辑
        if (btnLeft_state == LOW) {
            if (!bleMouse.isPressed(MOUSE_LEFT)) bleMouse.press(MOUSE_LEFT);
        } else {
            if (bleMouse.isPressed(MOUSE_LEFT)) bleMouse.release(MOUSE_LEFT);
        }

        // 右键逻辑
        if (btnRight_state == LOW) {
            if (!bleMouse.isPressed(MOUSE_RIGHT)) bleMouse.press(MOUSE_RIGHT);
        } else {
            if (bleMouse.isPressed(MOUSE_RIGHT)) bleMouse.release(MOUSE_RIGHT);
        }

        // 2. 检查 AR 离合器 (M5Core2 屏幕下方的触摸按键 BtnB)
        // 按住 BtnB 时暂停光标追踪，用于手腕回正
        if (M5.BtnB.isPressed()) {
            if (!isClutchActive) {
                isClutchActive = true;
                M5.Lcd.fillCircle(160, 120, 20, RED); // 屏幕亮红灯提示光标已锁定
            }
        } else {
            if (isClutchActive) {
                isClutchActive = false;
                M5.Lcd.fillCircle(160, 120, 20, BLACK); // 解除锁定
            }
        }

        // 3. 读取陀螺仪数据并计算位移
        if (!isClutchActive) {
            float gx, gy, gz;
            M5.IMU.getGyroData(&gx, &gy, &gz);

            // 减去校准补偿
            float gz_cal = gz - gyroOffsetZ;
            float gy_cal = gy - gyroOffsetY;

            // 直接将角速度转换为鼠标相对位移 (Delta)
            int8_t deltaX = -(gz_cal * gainX);
            int8_t deltaY = -(gy_cal * gainY);

            // 过滤手抖死区
            if (abs(deltaX) < deadzone) deltaX = 0;
            if (abs(deltaY) < deadzone) deltaY = 0;

            // 如果有移动，则发送报告
            if (deltaX != 0 || deltaY != 0) {
                bleMouse.move(deltaX, deltaY, 0); 
            }
        }
    }
    
    // 维持约 100Hz 的刷新率，保证光标顺滑
    delay(10); 
}