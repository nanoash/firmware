// PocketSentinel controlled lab fixture checks; no attack-module dispatch.
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include <esp_system.h>
#include <time.h>
#include "core/wifi/wifi_common.h"
#include "lab_access.h"
#include "tiny_intent.h"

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

void pocketSentinelMenu() {
  String goal=keyboard("",76,"Lab goal (full exercise)");
  if(TinyIntent::infer(goal)!=3) {
    displayWarning("Choose a full lab exercise",true); return;
  }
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
