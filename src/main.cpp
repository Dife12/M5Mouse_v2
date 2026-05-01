#include <M5Core2.h>
#include <Wire.h>
#include <BleMouse.h>
#include "M5UnitPbHub.h"
#include <MadgwickAHRS.h>

// 初始化 BLE 鼠标 (设备名称, 制造商, 电量百分比)
BleMouse bleMouse("XREAL Air Mouse", "M5Stack", 100);

// PbHub 設定
M5UnitPbHub pbhub;
#define BUTTON_CHANNEL 0 // Dual Button 连接至 CH0

// 灵敏度与手感设置
const float gainX = 25.0; 
const float gainY = 15.0; 
const int deadzone = 2; // 摇晃死区，过滤手抖

// Madgwick AHRS 滤波器
Madgwick filter;

// 记录上一帧的欧拉角
float lastYaw = 0.0;
float lastPitch = 0.0;

// 时间控制变量
unsigned long lastUpdate = 0;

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

    // 初始化 Madgwick 滤波器 (100Hz 采样率)
    filter.begin(100);

    M5.Lcd.clear(BLACK);
    M5.Lcd.setTextColor(WHITE, BLACK);
    M5.Lcd.setTextSize(2);
    M5.Lcd.setCursor(10, 10);
    M5.Lcd.println("XREAL Mouse Ready!");
    M5.Lcd.setTextSize(1);
    M5.Lcd.setCursor(10, 40);
    M5.Lcd.println("Waiting for Bluetooth connection...");

    // 启动蓝牙鼠标服务
    bleMouse.begin();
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

        // 3. 以 100Hz 固定频率读取 IMU 数据并更新滤波器
        if (millis() - lastUpdate >= 10) {
            lastUpdate = millis();

            // 读取加速度和陀螺仪数据
            float ax, ay, az;
            float gx, gy, gz;
            M5.IMU.getAccelData(&ax, &ay, &az);
            M5.IMU.getGyroData(&gx, &gy, &gz);

            // 更新 Madgwick 滤波器
            filter.updateIMU(gx, gy, gz, ax, ay, az);

            // 获取当前欧拉角
            float yaw = filter.getYaw();
            float pitch = filter.getPitch();

            // 如果离合键按下，同步 lastYaw 和 lastPitch
            if (isClutchActive) {
                lastYaw = yaw;
                lastPitch = pitch;
            } else {
                // 计算角度差值
                float deltaYaw = yaw - lastYaw;
                float deltaPitch = pitch - lastPitch;

                // 处理万向节死锁/跨界问题
                if (deltaYaw > 180) deltaYaw -= 360;
                else if (deltaYaw < -180) deltaYaw += 360;

                // 应用灵敏度增益和死区过滤
                int8_t deltaX = -(deltaYaw * gainX);
                int8_t deltaY = -(deltaPitch * gainY);

                if (abs(deltaX) < deadzone) deltaX = 0;
                if (abs(deltaY) < deadzone) deltaY = 0;

                // 发送鼠标移动报告
                if (deltaX != 0 || deltaY != 0) {
                    bleMouse.move(deltaX, deltaY, 0);
                }

                // 更新上一帧角度
                lastYaw = yaw;
                lastPitch = pitch;
            }
        }
    }
}