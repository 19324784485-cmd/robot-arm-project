#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <Servo.h>

// 舵机状态结构体
struct ServoState {
    long position;
    String name;
    int pin;
    Servo servo;
};

// 使用安全引脚
ServoState servos[3] = {
    {0, "A", 4},   // GPIO4 (D2) - 舵机A,0-80，摇臂初始位置竖直
    {90, "B", 5},  // GPIO5 (D1) - 舵机B,30-115，紫色横杠初始位置水平
    {24, "C", 12}  // GPIO12 (D6) -舵机C,24-70，夹爪初始闭合
};

const char* ssid = "OpenWrt";
const char* password = "password";
const char* mqttServer = "broker.emqx.io";
 
WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);
 
const int subQoS = 1;
const bool cleanSession = false;
const char* willTopic = "willTopic";
const char* willMsg = "willMsg";
const int willQos = 0;
const int willRetain = false;
const char* mqttUserName = "test-user";
const char* mqttPassword = "broker.emqx";

// 添加重连计数器
unsigned long lastReconnectAttempt = 0;
const unsigned long reconnectInterval = 5000;  // 5秒重连间隔
 
void setup() {
    Serial.begin(9600);
    delay(1000);
    
    Serial.println();
    Serial.println("=================================");
    Serial.println("ESP8266 Starting...");
    Serial.println("=================================");
    
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH);
    Serial.println("LED initialized");
    delay(200);
    
    // 初始化舵机（安全引脚）
    Serial.println("Initializing servos...");
    for(int i = 0; i < 3; i++) {
        Serial.print("  Servo ");
        Serial.print(servos[i].name);
        Serial.print(" on pin ");
        Serial.print(servos[i].pin);
        
        delay(200);
        servos[i].servo.attach(servos[i].pin);
        delay(100);
        servos[i].servo.write(servos[i].position);
        delay(100);
        
        Serial.println(" - OK");
    }
    
    Serial.println("\nConnecting to WiFi...");
    WiFi.mode(WIFI_STA);
    connectWifi();
    delay(500);
    
    Serial.println("\nSetting up MQTT...");
    mqttClient.setServer(mqttServer, 1883);
    mqttClient.setCallback(receiveCallback);
    delay(200);
    
    connectMQTTserver();
    
    Serial.println("\n=================================");
    Serial.println("Setup Complete!");
    Serial.println("=================================\n");
}
 
void loop() {
    // 检查 MQTT 连接状态
    if (!mqttClient.connected()) {
        unsigned long now = millis();
        // 限制重连频率，避免频繁尝试
        if (now - lastReconnectAttempt >= reconnectInterval) {
            lastReconnectAttempt = now;
            Serial.println("MQTT disconnected, attempting reconnect...");
            connectMQTTserver();
        }
    } else {
        mqttClient.loop();
    }
    
    // 让出CPU，避免看门狗复位
    delay(10);
}
 
void connectMQTTserver() {
    String clientId = "client-" + WiFi.macAddress();
    
    Serial.print("Connecting to MQTT broker...");
    
    if (mqttClient.connect(clientId.c_str(), mqttUserName, 
                           mqttPassword, willTopic, 
                           willQos, willRetain, willMsg, cleanSession)) { 
        Serial.println(" Connected!");
        Serial.print("  ClientId: ");
        Serial.println(clientId);
        Serial.print("  Server: ");
        Serial.println(mqttServer);
        delay(200);
        
        subscribeTopic();
    } else {
        Serial.print(" Failed! State: ");
        Serial.println(mqttClient.state());
    }   
}
 
void receiveCallback(char* topic, byte* payload, unsigned int length) {
    String message = "";
    Serial.print("\n[Message Received] Topic: ");
    Serial.print(topic);
    Serial.print(" | Payload: ");
    
    for (int i = 0; i < length; i++) {
        message += (char)payload[i];
        Serial.print((char)payload[i]);  
    }
    Serial.println();
    
    if (message.length() >= 3) {
        char direction = message.charAt(0);
        char servoId = message.charAt(1);
        long angel = message.substring(2).toInt();
        
        switch(servoId) {
            case 'a':
            case 'A':
                controlservo(0, direction, angel);
                break;
            case 'b':
            case 'B':
                controlservo(1, direction, angel);
                break;
            case 'c':
            case 'C':
                controlservo(2, direction, angel);
                break;
            default:
                Serial.print("Unknown motor ID: ");
                Serial.println(servoId);
                break;
        }
    } else {
        Serial.println("Command format error! Correct format: +a90");
    }
}
 
void controlservo(int servoIndex, char direction, long angel) {
    const int stepDelay = 20;
    
    int minLimit, maxLimit;
    switch(servoIndex) {
        case 0: minLimit = 0; maxLimit = 80; break;
        case 1: minLimit = 30; maxLimit = 115; break;
        case 2: minLimit = 24; maxLimit = 70; break;
        default: return;
    }
    
    long newposition;
    if (direction == '+') {
        newposition = servos[servoIndex].position + angel;
        Serial.print("  clockwise +");
    } else if (direction == '-') {
        newposition = servos[servoIndex].position - angel;
        Serial.print("  anticlockwise -");
    } else {
        Serial.println("Direction error!");
        return;
    }
    Serial.print(angel);
    Serial.print("°");
    
    int targetangle = constrain(newposition, minLimit, maxLimit);
    
    Serial.print(" | from ");
    Serial.print(servos[servoIndex].position);
    Serial.print("° to ");
    Serial.print(targetangle);
    if (newposition != targetangle) {
        Serial.print("° (limited)");
    }
    Serial.println();
    
    int maxangel = max((int)servos[servoIndex].position, targetangle);
    int minangel = min((int)servos[servoIndex].position, targetangle);
    
    for (int i = minangel; i <= maxangel; i++) {
        servos[servoIndex].servo.write(i);
        delay(stepDelay);
    }
    
    servos[servoIndex].position = targetangle;
    
    Serial.print("  Servo ");
    Serial.print(servos[servoIndex].name);
    Serial.print(" completed! Position: ");
    Serial.print(targetangle);
    Serial.println("°");
}
 
void subscribeTopic() {
    String topicString = "test-user/Pub-" + WiFi.macAddress();
    char subTopic[topicString.length() + 1];  
    strcpy(subTopic, topicString.c_str());
    
    Serial.print("Subscribing to topic: ");
    Serial.println(subTopic);
    
    if(mqttClient.subscribe(subTopic, subQoS)) {
        Serial.println("  Subscribe successful!");
    } else {
        Serial.println("  Subscribe failed!");
    }
}
 
void connectWifi() {
    WiFi.begin(ssid, password);
    
    Serial.print("  Connecting");
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
        delay(1000);
        Serial.print(".");
        attempts++;
    }
    
    Serial.println();
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("  WiFi Connected!");
        Serial.print("  IP Address: ");
        Serial.println(WiFi.localIP());
    } else {
        Serial.println("  WiFi Connection FAILED!");
    }
}
