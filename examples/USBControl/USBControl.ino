// Real onboard LED + uptime over USB. Requires ArduinoJson 6.x.
#include <ArduinoJson.h>
#include "secrets.h" // define const char PAIRING_TOKEN[] and unique DEVICE_ID[]; never publish.
#ifndef LED_BUILTIN
#error Select a board with a documented onboard LED
#endif
const bool ACTIVE_LOW=false; // Set only according to the board's documented onboard LED.
char line[384];size_t len=0;bool dropping=false,authorized=false;unsigned long last=0,authTime=0;
void emit(JsonDocument& d){serializeJson(d,Serial);Serial.println();}
void manifest(){StaticJsonDocument<384> d;d["type"]="manifest";d["protocol_version"]="0.1";d["device_id"]=DEVICE_ID;d["name"]="USB controller";JsonArray a=d.createNestedArray("channels");JsonObject c=a.createNestedObject();c["id"]="uptime";c["type"]="number";c["unit"]="s";c=a.createNestedObject();c["id"]="led";c["type"]="boolean";emit(d);}
bool led(){return digitalRead(LED_BUILTIN)==(ACTIVE_LOW?LOW:HIGH);}
void setLed(bool v){digitalWrite(LED_BUILTIN,v?(ACTIVE_LOW?LOW:HIGH):(ACTIVE_LOW?HIGH:LOW));}
void ready(){StaticJsonDocument<256> d;d["type"]="control_ready";d["device_id"]=DEVICE_ID;JsonObject o=d.createNestedArray("outputs").createNestedObject();o["id"]="led";o["type"]="boolean";o["label"]="Onboard LED";emit(d);}
void handle(){StaticJsonDocument<384> d;if(deserializeJson(d,line))return;const char* type=d["type"]|"";if(!strcmp(type,"control_auth")){authorized=!strcmp(d["token"]|"",PAIRING_TOKEN);if(authorized){authTime=millis();ready();}return;}if(!authorized||strcmp(type,"command")||strcmp(d["device_id"]|"",DEVICE_ID)||strcmp(d["target"]|"","led")||!d["value"].is<bool>())return;const char* request=d["request_id"]|"";if(!request[0]||strlen(request)>128)return;bool desired=d["value"].as<bool>();setLed(desired);if(led()!=desired)return;authTime=millis();d["type"]="ack";d["status"]="ok";emit(d);}
void setup(){pinMode(LED_BUILTIN,OUTPUT);setLed(false);Serial.begin(9600);manifest();}
void loop(){while(Serial.available()){char c=Serial.read();if(c=='\n'){if(!dropping){line[len]=0;handle();}len=0;dropping=false;}else if(c!='\r'){if(len<sizeof(line)-1&&!dropping)line[len++]=c;else dropping=true;}}if(millis()-last>=1000){last=millis();manifest();StaticJsonDocument<192> d;d["type"]="telemetry";d["device_id"]=DEVICE_ID;JsonObject v=d.createNestedObject("data");v["uptime"]=millis()/1000;v["led"]=led();emit(d);}}
