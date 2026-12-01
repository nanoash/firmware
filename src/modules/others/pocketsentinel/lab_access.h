#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>

// Shared controlled lab access adapter. Only two fixed routes on the fixture.
namespace LabAccess {
enum Role { ADMIN_FIXTURE, DEVICE_FIXTURE };
enum Result { ACK, DENIED, NO_ACK };
inline bool privateIP(const IPAddress &ip) {
  return ip[0]==10 || (ip[0]==172 && ip[1]>=16 && ip[1]<=31) ||
         (ip[0]==192 && ip[1]==168);
}
inline bool validToken(const String &t) {
  if(t.length()<12 || t.length()>48) return false;
  for(unsigned i=0;i<t.length();i++){
    char c=t[i];
    if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_')) return false;
  }
  return true;
}
inline const char *label(Result r) {
  return r==ACK?"fixture acknowledged":r==DENIED?"fixture denied":"no acknowledgement";
}
inline Result request(const IPAddress &ip, Role role, const String &token) {
  if(!privateIP(ip) || !validToken(token) || WiFi.status()!=WL_CONNECTED) return NO_ACK;
  WiFiClient client;
  HTTPClient req;
  req.setConnectTimeout(1200);
  req.setTimeout(1200);
  req.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  String path=role==ADMIN_FIXTURE?"/sentinel/admin-test":"/sentinel/device-test";
  if(!req.begin(client,"http://"+ip.toString()+":8765"+path)) return NO_ACK;
  req.addHeader("X-Lab-Token",token);
  int status=req.GET();
  bool acknowledged=status==200 && req.getSize()==17 && req.getString()=="POCKETSENTINEL_OK";
  req.end();
  return acknowledged?ACK:(status==401||status==403?DENIED:NO_ACK);
}
}
