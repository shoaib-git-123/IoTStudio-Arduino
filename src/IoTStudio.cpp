#include "IoTStudio.h"
#include <string.h>
#include <math.h>
namespace iotstudio {
namespace {
bool letter(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
bool digit(char c){return c>='0'&&c<='9';}
bool identifier(const char* s,bool device){
 if(!s||!(letter(*s)||(device?digit(*s):*s=='_')))return false;
 for(size_t i=0;s[i];++i){char c=s[i];if(i>=64||!(letter(c)||digit(c)||c=='_'||c=='.'||c=='-'))return false;}
 return true;
}
bool printable(const char* s,size_t limit,bool nonblank=false){
 if(!s)return false;
 bool content=false;
 for(size_t i=0;s[i];++i){unsigned char c=s[i];if(i>=limit||c<32||c>126)return false;if(c!=' ')content=true;}
 return !nonblank||content;
}
bool reserved(const char* s){const char* keys[]={"type","device_id","seq","timestamp","protocol_version","__proto__","constructor","prototype"};for(auto key:keys)if(!strcmp(s,key))return true;return false;}
const char* kindName(Kind k){switch(k){case Kind::Number:return "number";case Kind::Boolean:return "boolean";case Kind::Text:return "string";}return nullptr;}
}
Reading Reading::number(double v){Reading r(Kind::Number);r.value_.number=v;return r;}
Reading Reading::boolean(bool v){Reading r(Kind::Boolean);r.value_.boolean=v;return r;}
Reading Reading::text(const char* v){Reading r(Kind::Text);r.value_.text=v;return r;}
Telemetry::Telemetry(Print& out,const char* id,const char* name,const Channel* channels,uint8_t count):out_(out),id_(id),name_(name),channels_(channels),count_(count),sequence_(0),writeOk_(true),ready_(false){}
bool Telemetry::valid() const {
 if(!identifier(id_,true)||!printable(name_,80,true)||!channels_||count_<1||count_>MaxChannels)return false;
 for(uint8_t i=0;i<count_;++i){const Channel& c=channels_[i];if(!identifier(c.id,false)||reserved(c.id)||!kindName(c.kind)||(c.unit&&!printable(c.unit,16)))return false;for(uint8_t j=0;j<i;++j)if(!strcmp(c.id,channels_[j].id))return false;}
 return true;
}
void Telemetry::byte(char c){if(writeOk_&&out_.write(static_cast<uint8_t>(c))!=1)writeOk_=false;}
void Telemetry::literal(const char* s){while(*s&&writeOk_)byte(*s++);}
void Telemetry::quoted(const char* s){byte('"');while(*s&&writeOk_){if(*s=='"'||*s=='\\')byte('\\');byte(*s++);}byte('"');}
void Telemetry::unsignedValue(uint32_t value){char buffer[10];uint8_t i=0;do{buffer[i++]=char('0'+value%10);value/=10;}while(value);while(i)byte(buffer[--i]);}
void Telemetry::decimal(double v){
 // Bound range and use integer pieces; no printf floating support or locale dependency.
 if(v<0){byte('-');v=-v;}
 uint32_t whole=static_cast<uint32_t>(v);
 uint32_t fraction=static_cast<uint32_t>((v-double(whole))*1000.0+0.5);
 if(fraction>=1000){++whole;fraction=0;}
 unsignedValue(whole);byte('.');byte(char('0'+fraction/100));byte(char('0'+fraction/10%10));byte(char('0'+fraction%10));
}
bool Telemetry::finish(){byte('\n');if(!writeOk_)ready_=false;return writeOk_;}
bool Telemetry::manifest(){
 if(!valid()){ready_=false;return false;}
 writeOk_=true;
 // A leading LF resynchronizes the receiver after an interrupted earlier frame.
 byte('\n');literal("{\"type\":\"manifest\",\"protocol_version\":\"0.1\",\"device_id\":");quoted(id_);literal(",\"name\":");quoted(name_);literal(",\"channels\":[");
 for(uint8_t i=0;i<count_;++i){const Channel& c=channels_[i];if(i)byte(',');literal("{\"id\":");quoted(c.id);literal(",\"type\":");quoted(kindName(c.kind));if(c.unit){literal(",\"unit\":");quoted(c.unit);}byte('}');}
 literal("]}");ready_=finish();return ready_;
}
bool Telemetry::send(const Reading* readings,uint8_t count){
 if(!ready_||!valid()||!readings||count!=count_)return false;
 for(uint8_t i=0;i<count;++i){const Reading& r=readings[i];if(r.kind_!=channels_[i].kind)return false;if(r.kind_==Kind::Number&&(!isfinite(r.value_.number)||r.value_.number>1e9||r.value_.number< -1e9))return false;if(r.kind_==Kind::Text&&!printable(r.value_.text,128))return false;}
 writeOk_=true;literal("{\"type\":\"telemetry\",\"protocol_version\":\"0.1\",\"device_id\":");quoted(id_);literal(",\"seq\":");unsignedValue(sequence_+uint32_t(1));literal(",\"data\":{");
 for(uint8_t i=0;i<count;++i){const Reading& r=readings[i];if(i)byte(',');quoted(channels_[i].id);byte(':');switch(r.kind_){case Kind::Number:decimal(r.value_.number);break;case Kind::Boolean:literal(r.value_.boolean?"true":"false");break;case Kind::Text:quoted(r.value_.text);break;}}
 literal("}}");if(!finish())return false;++sequence_;return true;
}
}
