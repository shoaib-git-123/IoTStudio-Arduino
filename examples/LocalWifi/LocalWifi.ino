// Direct local HTTPS device. Requires ArduinoJson 6.x and generated secrets.h.
#include <ArduinoJson.h>
#include "secrets.h"
#ifdef ESP8266
#include <ESP8266WiFi.h>
#include <ESP8266WebServerSecure.h>
BearSSL::ESP8266WebServerSecure server(8443);
#elif defined(ESP32)
#include <WiFi.h>
#include <esp_https_server.h>
httpd_handle_t server = nullptr;
#else
#error Select an ESP32 or ESP8266 board
#endif
#include <WiFiUdp.h>
WiFiUDP discoveryUdp;
#ifndef LED_BUILTIN
#define LED_BUILTIN -1
#endif
// Verify your board's onboard LED pin and active level before changing these.
const int LED_PIN = LED_BUILTIN;
#ifdef ESP8266
const bool LED_ACTIVE_LOW = true;
#else
const bool LED_ACTIVE_LOW = false;
#endif
String deviceId;
bool ledState(){return LED_PIN>=0 && digitalRead(LED_PIN)==(LED_ACTIVE_LOW?LOW:HIGH);}
void setLed(bool state){if(LED_PIN>=0)digitalWrite(LED_PIN,state?(LED_ACTIVE_LOW?LOW:HIGH):(LED_ACTIVE_LOW?HIGH:LOW));}
bool authorized(const String& value){String expected=String("Bearer ")+PAIRING_TOKEN;if(value.length()!=expected.length())return false;unsigned char d=0;for(unsigned i=0;i<expected.length();i++)d|=value[i]^expected[i];return d==0;}
void channel(JsonArray a,const char* id,const char* type,const char* unit=nullptr){JsonObject c=a.createNestedObject();c["id"]=id;c["type"]=type;if(unit)c["unit"]=unit;}
String snapshot(){DynamicJsonDocument d(2048);d["protocol"]="iotstudio-lan-1";JsonObject m=d.createNestedObject("manifest");m["type"]="manifest";m["protocol_version"]="0.1";m["device_id"]=deviceId;m["name"]="ESP local controller";JsonArray channels=m.createNestedArray("channels");channel(channels,"uptime","number","s");channel(channels,"free_heap","number","B");if(LED_PIN>=0)channel(channels,"led","boolean");JsonObject t=d.createNestedObject("telemetry");t["type"]="telemetry";t["device_id"]=deviceId;JsonObject values=t.createNestedObject("data");values["uptime"]=millis()/1000;values["free_heap"]=ESP.getFreeHeap();JsonArray outs=d.createNestedArray("outputs");if(LED_PIN>=0){values["led"]=ledState();JsonObject o=outs.createNestedObject();o["id"]="led";o["label"]="Onboard LED";o["type"]="boolean";}String out;serializeJson(d,out);return out;}
String command(const String& body){if(body.length()>1024||LED_PIN<0)return "";DynamicJsonDocument d(768);if(deserializeJson(d,body))return "";const char* request=d["request_id"]|"";if(d.size()!=5||!request[0]||strlen(request)>128||strcmp(d["type"]|"","command")||deviceId!=String(d["device_id"]|"")||strcmp(d["target"]|"","led")||!d["value"].is<bool>())return "";bool desired=d["value"].as<bool>();setLed(desired);if(ledState()!=desired)return "";d["type"]="ack";d["status"]="ok";String out;serializeJson(d,out);return out;}
#ifdef ESP8266
void startServer(){server.getServer().setRSACert(new BearSSL::X509List(SERVER_CERT),new BearSSL::PrivateKey(SERVER_KEY));server.collectHeaders();server.on("/v1/status",HTTP_GET,[]{if(!authorized(server.header("Authorization")))server.send(401,"application/json","{}");else server.send(200,"application/json",snapshot());});server.on("/v1/command",HTTP_POST,[]{if(!authorized(server.header("Authorization"))){server.send(401,"application/json","{}");return;}String result=command(server.arg("plain"));server.send(result.length()?200:400,"application/json",result.length()?result:String("{}"));});server.begin();}
#else
esp_err_t reply(httpd_req_t* req,const char* status,const String& body){httpd_resp_set_status(req,status);httpd_resp_set_type(req,"application/json");return httpd_resp_send(req,body.c_str(),body.length());}
bool auth(httpd_req_t* req){char header[140];if(httpd_req_get_hdr_value_str(req,"Authorization",header,sizeof(header))!=ESP_OK)return false;return authorized(String(header));}
esp_err_t getStatus(httpd_req_t* req){if(!auth(req))return reply(req,"401 Unauthorized","{}");return reply(req,"200 OK",snapshot());}
esp_err_t postCommand(httpd_req_t* req){if(!auth(req))return reply(req,"401 Unauthorized","{}");if(!req->content_len||req->content_len>1024)return reply(req,"400 Bad Request","{}");char body[1025];size_t len=0;while(len<req->content_len){int n=httpd_req_recv(req,body+len,req->content_len-len);if(n<=0)return ESP_FAIL;len+=n;}body[len]=0;String result=command(String(body));return reply(req,result.length()?"200 OK":"400 Bad Request",result.length()?result:String("{}"));}
void startServer(){httpd_ssl_config_t config=HTTPD_SSL_CONFIG_DEFAULT();config.port_secure=8443;config.servercert=(const uint8_t*)SERVER_CERT;config.servercert_len=sizeof(SERVER_CERT);config.prvtkey_pem=(const uint8_t*)SERVER_KEY;config.prvtkey_len=sizeof(SERVER_KEY);config.httpd.max_open_sockets=2;config.httpd.lru_purge_enable=true;config.httpd.recv_wait_timeout=4;config.httpd.send_wait_timeout=4;if(httpd_ssl_start(&server,&config)!=ESP_OK){Serial.println("TLS server failed");return;}httpd_uri_t status={};status.uri="/v1/status";status.method=HTTP_GET;status.handler=getStatus;httpd_register_uri_handler(server,&status);httpd_uri_t cmd={};cmd.uri="/v1/command";cmd.method=HTTP_POST;cmd.handler=postCommand;httpd_register_uri_handler(server,&cmd);}
#endif
// Discovery advertises only a port; authorization and TLS still required.
void discover(){
  static unsigned long last = 0;
  int n=discoveryUdp.parsePacket(); if(n<=0)return;
  char query[64]; int got=discoveryUdp.read(query,sizeof(query)-1);
  while(discoveryUdp.available())discoveryUdp.read();
  const char prefix[]="iotstudio-discover-v1 "; const size_t plen=sizeof(prefix)-1;
  if(n!=int(plen+32)||got!=n||memcmp(query,prefix,plen)||millis()-last<100)return;
  for(size_t i=plen;i<plen+32;i++)if(!((query[i]>='0'&&query[i]<='9')||(query[i]>='a'&&query[i]<='f')))return;
  IPAddress peer=discoveryUdp.remoteIP();
  if(!(peer[0]==10||(peer[0]==172&&peer[1]>=16&&peer[1]<=31)||(peer[0]==192&&peer[1]==168)))return;
  uint16_t port=discoveryUdp.remotePort();
  if(discoveryUdp.beginPacket(peer,port)){discoveryUdp.print("iotstudio-discovery-v1 ");discoveryUdp.write((const uint8_t*)(query+plen),32);discoveryUdp.print(" 8443");discoveryUdp.endPacket();last=millis();}
}
void setup(){Serial.begin(115200);if(LED_PIN>=0){pinMode(LED_PIN,OUTPUT);setLed(false);}WiFi.mode(WIFI_STA);WiFi.begin(WIFI_SSID,WIFI_PASSWORD);while(WiFi.status()!=WL_CONNECTED){delay(500);}deviceId="esp-"+WiFi.macAddress();deviceId.replace(":","");Serial.println(WiFi.localIP());if(WiFi.localIP().toString()!=DEVICE_IP){Serial.println("IP differs from certificate. Reserve IP and regenerate credentials.");return;}startServer();discoveryUdp.begin(38443);Serial.println("Local HTTPS controller ready");}
void loop(){
#ifdef ESP8266
server.handleClient();
#endif
if(WiFi.status()==WL_CONNECTED)discover();else if(LED_PIN>=0)setLed(false);delay(10);}
