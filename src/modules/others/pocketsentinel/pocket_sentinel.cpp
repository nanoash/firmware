// PocketSentinel controlled lab fixture checks; no attack-module dispatch.
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/scrollableTextArea.h"
#include <esp_system.h>
#include <time.h>
#include <cstring>
#include "core/wifi/wifi_common.h"
#include "lab_access.h"
#include "tiny_intent.h"
#include "generate.h"

namespace {
constexpr const char *reportPath = "/pocketsentinel.csv";
bool appendReport(uint32_t run, const char *event, const char *result, unsigned long elapsed) {
  if (!setupSdCard()) return false;
  File f=SD.open(reportPath, FILE_APPEND);
  if (!f) return false;
  bool ok=true;
  if (f.size()==0) ok=f.println("run_id,unix_time,uptime_ms,event,result,elapsed_ms")>0;
  const time_t now=time(nullptr);
  // Zero denotes an unavailable or unsynchronized clock.
  const long long epoch=now>1700000000 ? (long long)now : 0;
  const size_t written=f.printf("%08lx,%lld,%lu,%s,%s,%lu\n",
      (unsigned long)run,epoch,(unsigned long)millis(),event,result,elapsed);
  f.flush();
  f.close();
  return ok && written>0;
}
}

static void runConfirmedLabExercise() {
  if(WiFi.status()!=WL_CONNECTED) {
    displayInfo("Select your lab Wi-Fi",true);
    wifiConnectMenu(WIFI_MODE_STA);
  }
  if(WiFi.status()!=WL_CONNECTED) return;
  String ssid=keyboard("",32,"Confirm current lab SSID");
  if(ssid!=WiFi.SSID()) {displayError("SSID mismatch",true);return;}
  IPAddress admin,device;
  if(!admin.fromString(keyboard("",15,"Admin fixture IPv4"))||!LabAccess::privateIP(admin)) return;
  if(!device.fromString(keyboard("",15,"Device fixture IPv4"))||!LabAccess::privateIP(device)) return;
  String at=keyboard("",48,"Disposable admin token",true);
  String dt=keyboard("",48,"Disposable device token",true);
  if(!LabAccess::validToken(at)||!LabAccess::validToken(dt)) return;
  if(keyboard("",5,"Two fixture requests: START")!="START") return;
  if(WiFi.SSID()!=ssid) return;
  const uint32_t run=esp_random();
  bool logged=appendReport(run,"exercise","started",0);
  const unsigned long begin=millis();
  auto a=LabAccess::request(admin,LabAccess::ADMIN_FIXTURE,at);
  logged=appendReport(run,"admin_fixture",LabAccess::label(a),millis()-begin) && logged;
  const unsigned long deviceStart=millis();
  const bool sameNetwork=WiFi.status()==WL_CONNECTED && WiFi.SSID()==ssid;
  auto d=sameNetwork?LabAccess::request(device,LabAccess::DEVICE_FIXTURE,dt):LabAccess::NO_ACK;
  logged=appendReport(run,"device_fixture",sameNetwork?LabAccess::label(d):"skipped_network_changed",millis()-deviceStart) && logged;
  at="";dt="";
  logged=appendReport(run,"exercise","finished",millis()-begin) && logged;
  char id[9];
  snprintf(id,sizeof(id),"%08lx",(unsigned long)run);
  String result=String("Admin: ")+LabAccess::label(a)+"\nDevice: "+(sameNetwork?LabAccess::label(d):"skipped")+"\nRun: "+id;
  result+=logged?"\nSaved: pocketsentinel.csv":"\nSD report incomplete";
  displayInfo(result,true);
}

namespace {
// Store only fixed diagnostic categories, never prompts, replies, addresses or credentials.
constexpr const char *memoryPath="/pocketsentinel_topics.bin";
constexpr size_t memoryLimit=128;
enum Topic : uint8_t { NONE=0, WIFI=1, DEVICE=2, STORAGE=3, REPORT=4 };
const char *topicName(Topic t) {
  switch(t) {
    case WIFI: return "Wi-Fi status";
    case DEVICE: return "Device information";
    case STORAGE: return "SD card status";
    case REPORT: return "Exercise report";
    default: return "None";
  }
}
struct TopicMemory {
  uint8_t entries[memoryLimit]={};
  size_t count=0;
  bool loaded=false;
  bool load() {
    count=0;
    loaded=false;
    if(!setupSdCard()) return false;
    if(!SD.exists(memoryPath)) {loaded=true;return true;}
    File f=SD.open(memoryPath,FILE_READ);
    if(!f) return false;
    if(f.size()>memoryLimit) {f.close();return false;}
    while(f.available() && count<memoryLimit) {
      int v=f.read();
      if(v<WIFI || v>REPORT) {f.close();count=0;return false;}
      entries[count++]=(uint8_t)v;
    }
    f.close();loaded=true;return true;
  }
  Topic last() const {return count?static_cast<Topic>(entries[count-1]):NONE;}
  bool remember(Topic t) {
    if(t<WIFI || t>REPORT) return false;
    if(!loaded && !load()) return false;
    if(count==memoryLimit) {
      memmove(entries,entries+1,memoryLimit-1);
      count--;
    }
    entries[count++]=static_cast<uint8_t>(t);
    File f=SD.open(memoryPath,FILE_WRITE);
    if(!f) return false;
    bool ok=f.write(entries,count)==count;
    f.flush();f.close();return ok;
  }
  bool clear() {
    if(!setupSdCard()) return false;
    if(SD.exists(memoryPath) && !SD.remove(memoryPath)) return false;
    count=0;loaded=true;return true;
  }
  String summary() const {
    if(!loaded) return "Topic memory unavailable. Check SD card.";
    String result=String("Last topic: ")+topicName(last())+"\nRemembered topics: "+String(count);
    for(int i=1;i<=4;i++){
      unsigned n=0;
      for(size_t k=0;k<count;k++) if(entries[k]==i) n++;
      result+="\n";result+=topicName(static_cast<Topic>(i));result+=": ";result+=String(n);
    }
    return result+"\nOnly diagnostic categories are saved.";
  }
};
void showReply(const String &reply) {
  ScrollableTextArea area("PocketSentinel");
  area.fromString(reply);
  area.show(true);
}
String wifiReply() {
  if(WiFi.status()!=WL_CONNECTED) return "Wi-Fi is disconnected.";
  return String("Connected: ")+WiFi.SSID()+"\nLocal IP: "+WiFi.localIP().toString()+
    "\nGateway: "+WiFi.gatewayIP().toString()+"\nRSSI: "+String(WiFi.RSSI())+" dBm";
}
String lastReport() {
  if(!setupSdCard()) return "SD card unavailable.";
  File f=SD.open(reportPath,FILE_READ);
  if(!f) return "No exercise report yet.";
  // Read only a bounded tail, not arbitrary files.
  const size_t size=f.size();
  const size_t start=size>1800?size-1800:0;
  if(start && !f.seek(start)){f.close();return "Unable to read report.";}
  if(start) {while(f.available() && f.read()!='\n'){}}
  String tail;
  tail.reserve(1801);
  while(f.available() && tail.length()<1800){
    int c=f.read();
    if(c<0) break;
    if(c=='\n' || (c>=32 && c<=126)) tail+=(char)c;
  }
  f.close();
  return String("Recent exercise records\n")+tail;
}
String deviceReply() {
  return String("Free heap: ")+String(ESP.getFreeHeap())+" bytes\nFlash: "+
    String(ESP.getFlashChipSize())+" bytes\nUptime: "+String(millis()/1000)+" seconds";
}
String sdReply(){
  if(!setupSdCard()) return "SD card unavailable.";
  return String("SD mounted\nCard size: ")+String((unsigned long)(SD.cardSize()/1048576ULL))+" MiB";
}
String readTopic(Topic topic) {
  switch (topic) {
    case WIFI: return wifiReply();
    case DEVICE: return deviceReply();
    case STORAGE: return sdReply();
    case REPORT: return lastReport();
    default: return "No remembered diagnostic topic.";
  }
}

unsigned observationCondition(Topic topic, const String &observation) {
  switch (topic) {
    case DEVICE: return 0;
    case STORAGE: return observation.startsWith("SD mounted") ? 1 : 6;
    case WIFI: return observation.startsWith("Connected:") ? 2 : 3;
    case REPORT:
      if (observation.startsWith("Recent exercise records")) return 4;
      return observation.startsWith("No exercise report") ? 5 : 7;
    default: return PocketLanguage::conditions;
  }
}

Topic explanationTopic(String prompt, Topic fallback) {
  prompt.replace("wi-fi", "wifi");
  if (prompt.indexOf("wifi") >= 0 || prompt.indexOf("signal") >= 0 ||
      prompt.indexOf("network") >= 0 || prompt.indexOf("gateway") >= 0) return WIFI;
  if (prompt.indexOf("heap") >= 0 || prompt.indexOf("memory") >= 0 ||
      prompt.indexOf("device") >= 0 || prompt.indexOf("uptime") >= 0) return DEVICE;
  if (prompt.indexOf("storage") >= 0 || prompt.indexOf("card") >= 0 ||
      prompt.indexOf("capacity") >= 0) return STORAGE;
  if (prompt.indexOf("report") >= 0 || prompt.indexOf("exercise") >= 0) return REPORT;
  return fallback;
}

}
void pocketSentinelMenu() {
  String lastReply="No response in this session.";
  Topic sessionTopic=NONE;
  String observation;
  TopicMemory memory;
  memory.load();
  while(true) {
    String prompt=keyboard("",76,"Ask PocketSentinel (help)");
    if(prompt=="\x1B" || prompt.length()==0) return;
    prompt.trim(); prompt.toLowerCase();
    if(prompt=="exit" || prompt=="back" || prompt=="quit") return;
    if(prompt=="full exercise" || prompt=="run full lab exercise"){
      // Explicit command and existing START review are both required.
      runConfirmedLabExercise();
      lastReply="Lab exercise screen closed. Ask for the report to review saved results.";
      continue;
    }
    if(prompt=="repeat" || prompt=="last response") {
      showReply(lastReply); continue;
    }
    Topic topic=NONE;
    if(prompt=="forget memory" || prompt=="clear memory") {
      if(keyboard("",5,"Clear saved topics? Type CLEAR")=="CLEAR")
        { sessionTopic=NONE; observation=""; lastReply=memory.clear()?"Saved topics cleared. Exercise CSV retained.":"Could not clear topics."; }
      else lastReply="Memory unchanged.";
    } else if(prompt=="what do you remember" || prompt=="show memory" || prompt=="last topic") {
      memory.load();
      lastReply=memory.summary();
    } else if(prompt=="refresh last topic" || prompt=="refresh") {
      topic=sessionTopic!=NONE ? sessionTopic : memory.last();
      lastReply=readTopic(topic);
    } else if(prompt.startsWith("explain") || prompt.startsWith("what does") ||
              prompt=="what about that" || prompt=="what did that show") {
      topic=explanationTopic(prompt,sessionTopic!=NONE ? sessionTopic : memory.last());
      if(topic==NONE) {
        lastReply="Which result should I explain? Try Wi-Fi, heap, storage or report.";
      } else {
        if(topic!=sessionTopic || !observation.length()) observation=readTopic(topic);
        sessionTopic=topic;
        lastReply=String("Observed result\n")+observation+"\n\n"+
          PocketLanguage::explain(observationCondition(topic, observation));
        if(!memory.remember(topic)) lastReply+="\nTopic not saved to SD.";
      }
      showReply(lastReply);
      continue;
    } else if(prompt=="help" || prompt=="what can you do"){
      lastReply="Type explain heap or explain that. Ask for Wi-Fi status, device information, SD card status, recent exercise report, or full exercise. Ask show memory, refresh last topic, or forget memory. Type exit to return.";
    } else if(prompt.indexOf("wifi")>=0 || prompt.indexOf("wi-fi")>=0 || prompt.indexOf("connection details")>=0){
      topic=WIFI;lastReply=wifiReply();
    } else if(prompt.indexOf("report")>=0 || prompt.indexOf("history")>=0 || prompt.indexOf("last exercise")>=0){
      topic=REPORT;lastReply=lastReport();
    } else if(prompt.indexOf("sd card")>=0 || prompt.indexOf("storage")>=0){
      topic=STORAGE;lastReply=sdReply();
    } else if(prompt.indexOf("device info")>=0 || prompt.indexOf("memory")>=0 || prompt.indexOf("uptime")>=0 || prompt.indexOf("free heap")>=0){
      topic=DEVICE;lastReply=deviceReply();
    } else {
      int intent=TinyIntent::infer(prompt);
      lastReply=intent==3?"For the controlled lab exercise, type full exercise. No network action has been started.":"Not a supported command. Type help for the available commands.";
    }
    if(topic!=NONE) { sessionTopic=topic; observation=lastReply; }
    if(topic!=NONE && !memory.remember(topic)) lastReply+="\nTopic not saved to SD.";
    showReply(lastReply);
  }
}
