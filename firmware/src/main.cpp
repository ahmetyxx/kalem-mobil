#include <Arduino.h>
#include <WiFi.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include "esp_heap_caps.h"

SemaphoreHandle_t cameraLock;
bool cameraReady=false;
SemaphoreHandle_t photoLock;
volatile bool photoMode=false;
uint8_t *photoData=nullptr;
size_t photoLength=0;
uint32_t photoId=0;
volatile bool photoFailed=false;

void takeButtonPhoto(){
 if(!cameraReady || xSemaphoreTake(cameraLock,pdMS_TO_TICKS(8000))!=pdTRUE) return;
 sensor_t *sensor=esp_camera_sensor_get();
 sensor->set_framesize(sensor,psramFound()?FRAMESIZE_UXGA:FRAMESIZE_VGA);
 // Flush queued preview frames after changing the sensor resolution.
 for(int i=0;i<2;i++){camera_fb_t *old=esp_camera_fb_get();if(old)esp_camera_fb_return(old);}
 camera_fb_t *frame=esp_camera_fb_get();
 uint8_t *copy=nullptr; size_t length=0;
 if(frame){length=frame->len;copy=static_cast<uint8_t *>(heap_caps_malloc(length,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(copy)memcpy(copy,frame->buf,length);esp_camera_fb_return(frame);}
 sensor->set_framesize(sensor,psramFound()?FRAMESIZE_SXGA:FRAMESIZE_VGA);
 xSemaphoreGive(cameraLock);
 photoFailed=copy==nullptr;
 if(copy){xSemaphoreTake(photoLock,portMAX_DELAY);free(photoData);photoData=copy;photoLength=length;++photoId;Serial.printf("BUTTON PHOTO: id=%lu, bytes=%u\n",static_cast<unsigned long>(photoId),static_cast<unsigned>(length));xSemaphoreGive(photoLock);}
 else Serial.println("BUTTON PHOTO: ERROR");
}

esp_err_t modeHandler(httpd_req_t *req){
 char query[48],value[16];
 if(httpd_req_get_url_query_str(req,query,sizeof(query))!=ESP_OK || httpd_query_key_value(query,"value",value,sizeof(value))!=ESP_OK || (strcmp(value,"photo")!=0&&strcmp(value,"video")!=0))return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"value=photo veya video gerekli");
 photoMode=strcmp(value,"photo")==0;
 return httpd_resp_sendstr(req,photoMode?"photo":"video");
}
esp_err_t statusHandler(httpd_req_t *req){
 char json[160];xSemaphoreTake(photoLock,portMAX_DELAY);
 snprintf(json,sizeof(json),"{\"photoId\":%lu,\"photoError\":%s,\"mode\":\"%s\"}",static_cast<unsigned long>(photoId),photoFailed?"true":"false",photoMode?"photo":"video");xSemaphoreGive(photoLock);
 httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");return httpd_resp_sendstr(req,json);
}
esp_err_t photoHandler(httpd_req_t *req){
 xSemaphoreTake(photoLock,portMAX_DELAY);
 if(!photoData){xSemaphoreGive(photoLock);return httpd_resp_send_err(req,HTTPD_404_NOT_FOUND,"Henuz fotograf cekilmedi");}
 size_t length=photoLength;uint32_t savedId=photoId;
 uint8_t *copy=static_cast<uint8_t *>(heap_caps_malloc(length,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
 if(copy)memcpy(copy,photoData,length);
 xSemaphoreGive(photoLock);
 if(!copy)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Fotograf aktarimi icin bellek yok");
 httpd_resp_set_type(req,"image/jpeg");httpd_resp_set_hdr(req,"Cache-Control","no-store");
 char id[24];snprintf(id,sizeof(id),"%lu",static_cast<unsigned long>(savedId));httpd_resp_set_hdr(req,"X-Photo-Id",id);
 esp_err_t result=ESP_OK;
 for(size_t offset=0;offset<length && result==ESP_OK;offset+=4096){size_t count=length-offset;if(count>4096)count=4096;result=httpd_resp_send_chunk(req,reinterpret_cast<const char *>(copy+offset),count);}
 if(result==ESP_OK)result=httpd_resp_send_chunk(req,nullptr,0);
 free(copy);return result;
}

// Short requests must not leave idle persistent sockets occupying this small server.
esp_err_t controlHandler(httpd_req_t *req){
 uint32_t started=millis();httpd_resp_set_hdr(req,"Connection","close");
 esp_err_t result;
 if(strncmp(req->uri,"/mode",5)==0)result=modeHandler(req);
 else if(strncmp(req->uri,"/status",7)==0)result=statusHandler(req);
 else result=photoHandler(req);
 Serial.printf("HTTP %s: %ld, %lu ms\n",req->uri,static_cast<long>(result),static_cast<unsigned long>(millis()-started));
 httpd_sess_trigger_close(req->handle,httpd_req_to_sockfd(req));return result;
}

constexpr char SSID[] = "Kalem-Kamera";
constexpr char PASSWORD[] = "kalem2026";
httpd_handle_t server = nullptr;
httpd_handle_t streamServer = nullptr;
esp_err_t streamHandler(httpd_req_t *req) {
 if(!cameraReady) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Kamera takili degil veya baslatilamadi");
 httpd_resp_set_type(req,"multipart/x-mixed-replace;boundary=kalemframe");
 httpd_resp_set_hdr(req,"Cache-Control","no-store");
 while(!photoMode){
  if(xSemaphoreTake(cameraLock,pdMS_TO_TICKS(8000))!=pdTRUE) return ESP_FAIL;
  camera_fb_t *frame=esp_camera_fb_get();
 if(!frame) {
  xSemaphoreGive(cameraLock);
  Serial.println("STREAM: Kamera kare uretemedi");
  return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Kamera goruntu uretemedi; yeniden deneyin");
 }
  char header[128];
  int length=snprintf(header,sizeof(header),"\r\n--kalemframe\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",static_cast<unsigned>(frame->len));
  esp_err_t result=httpd_resp_send_chunk(req,header,length);
  if(result==ESP_OK) result=httpd_resp_send_chunk(req,reinterpret_cast<const char *>(frame->buf),frame->len);
  esp_camera_fb_return(frame);
  xSemaphoreGive(cameraLock);
  if(result!=ESP_OK) return result;
  vTaskDelay(pdMS_TO_TICKS(30));
 }
 return httpd_resp_send_chunk(req,nullptr,0);
}
const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="tr"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Kalem Kamera</title>
<style>body{background:#151b23;color:#eef;font:18px system-ui;max-width:900px;margin:30px auto;padding:16px}img{width:100%;border-radius:12px}button,a{display:inline-block;background:#86dbb5;color:#12251c;padding:12px;border:0;border-radius:8px;margin:10px 8px 10px 0;text-decoration:none;font:inherit}</style>
<h1>Kalem Kamera</h1><p>Goruntu otomatik yenilenir.</p><button id="toggle">Duraklat</button><a href="/capture?download=1">Fotograf indir</a><p id="status">Kameraya baglaniliyor...</p><img id="camera" alt="Kamera goruntusu">
<script>let running=true;const img=document.querySelector('#camera'),status=document.querySelector('#status');function refresh(){if(running)img.src='/capture?t='+Date.now()}img.onload=()=>{status.textContent='Goruntu alindi';if(running)setTimeout(refresh,300)};img.onerror=()=>{status.textContent='Goruntu alinamadi. Kamera baglantisini kontrol et.';if(running)setTimeout(refresh,2000)};document.querySelector('#toggle').onclick=function(){running=!running;this.textContent=running?'Duraklat':'Devam et';if(running)refresh()};refresh();</script></html>)HTML";
esp_err_t indexHandler(httpd_req_t *req) {
 httpd_resp_set_type(req,"text/html; charset=utf-8");
 return httpd_resp_send(req,PAGE,HTTPD_RESP_USE_STRLEN);
}
esp_err_t captureHandler(httpd_req_t *req) {
 if(!cameraReady) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Kamera baslatilamadi. Seri monitoru kontrol edin.");
 if(xSemaphoreTake(cameraLock,pdMS_TO_TICKS(8000))!=pdTRUE)return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Kamera mesgul");
 camera_fb_t *frame=esp_camera_fb_get();
 if(!frame){xSemaphoreGive(cameraLock);return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Fotograf alinamadi");}
 httpd_resp_set_type(req,"image/jpeg");
 httpd_resp_set_hdr(req,"Cache-Control","no-store");
 char query[64],value[8];
 if(httpd_req_get_url_query_str(req,query,sizeof(query))==ESP_OK && httpd_query_key_value(query,"download",value,sizeof(value))==ESP_OK && strcmp(value,"1")==0)
  httpd_resp_set_hdr(req,"Content-Disposition","attachment; filename=kalem-fotograf.jpg");
 esp_err_t result=httpd_resp_send(req,reinterpret_cast<const char *>(frame->buf),frame->len);
 esp_camera_fb_return(frame);
 xSemaphoreGive(cameraLock);
 return result;
}
void setup() {
 Serial.begin(115200);
 cameraLock=xSemaphoreCreateMutex();photoLock=xSemaphoreCreateMutex();
 pinMode(D1,INPUT_PULLUP);
 delay(1500);
 camera_config_t c={};
 c.ledc_channel=LEDC_CHANNEL_0; c.ledc_timer=LEDC_TIMER_0;
 c.pin_d0=15; c.pin_d1=17; c.pin_d2=18; c.pin_d3=16;
 c.pin_d4=14; c.pin_d5=12; c.pin_d6=11; c.pin_d7=48;
 c.pin_xclk=10; c.pin_pclk=13; c.pin_vsync=38; c.pin_href=47;
 c.pin_sccb_sda=40; c.pin_sccb_scl=39; c.pin_pwdn=-1; c.pin_reset=-1;
 c.xclk_freq_hz=10000000; c.pixel_format=PIXFORMAT_JPEG;
 // Allocate a large JPEG buffer before selecting the live preview resolution.
 c.frame_size=psramFound()?FRAMESIZE_UXGA:FRAMESIZE_VGA;
 c.jpeg_quality=12; c.fb_count=psramFound()?2:1;
 c.fb_location=psramFound()?CAMERA_FB_IN_PSRAM:CAMERA_FB_IN_DRAM;
 c.grab_mode=CAMERA_GRAB_WHEN_EMPTY;
 esp_err_t err=esp_camera_init(&c);
 cameraReady=err==ESP_OK;
 Serial.printf("CAMERA: %s (0x%x), PSRAM: %lu bytes\n",cameraReady?"OK":"ERROR",err,ESP.getPsramSize());
 if(cameraReady) {
  sensor_t *s=esp_camera_sensor_get();
  Serial.printf("Sensor PID: 0x%04x\n",s->id.PID);
  s->set_framesize(s,psramFound()?FRAMESIZE_SXGA:FRAMESIZE_VGA);
  if(s->id.PID==OV3660_PID){s->set_vflip(s,1);s->set_brightness(s,1);s->set_saturation(s,-2);}
  camera_fb_t *test=esp_camera_fb_get();
  Serial.printf("Ilk fotograf: %u bytes\n",test?static_cast<unsigned>(test->len):0);
  if(test) Serial.printf("Goruntu boyutu: %u x %u\n",static_cast<unsigned>(test->width),static_cast<unsigned>(test->height));
  if(test) esp_camera_fb_return(test);
 }
 WiFi.mode(WIFI_AP);
 WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0));
 if(!WiFi.softAP(SSID,PASSWORD)){Serial.println("Wi-Fi agi baslatilamadi");return;}
 httpd_config_t config=HTTPD_DEFAULT_CONFIG();
 config.lru_purge_enable=true;
 config.recv_wait_timeout=3;
 config.send_wait_timeout=5;
 if(httpd_start(&server,&config)==ESP_OK){
  httpd_uri_t index={}; index.uri="/"; index.method=HTTP_GET; index.handler=indexHandler; httpd_register_uri_handler(server,&index);
  httpd_uri_t capture={}; capture.uri="/capture"; capture.method=HTTP_GET; capture.handler=captureHandler; httpd_register_uri_handler(server,&capture);
  httpd_uri_t mode={};mode.uri="/mode";mode.method=HTTP_GET;mode.handler=controlHandler;httpd_register_uri_handler(server,&mode);
  httpd_uri_t status={};status.uri="/status";status.method=HTTP_GET;status.handler=controlHandler;httpd_register_uri_handler(server,&status);
  httpd_uri_t photo={};photo.uri="/photo";photo.method=HTTP_GET;photo.handler=controlHandler;httpd_register_uri_handler(server,&photo);
  Serial.printf("Wi-Fi: %s\nSifre: %s\nAdres: http://%s\n",SSID,PASSWORD,WiFi.softAPIP().toString().c_str());
 }else Serial.println("HTTP sunucusu baslatilamadi");
 httpd_config_t streamConfig=HTTPD_DEFAULT_CONFIG();
 streamConfig.server_port=81;
 streamConfig.ctrl_port=32769;
 if(httpd_start(&streamServer,&streamConfig)==ESP_OK){
  httpd_uri_t stream={}; stream.uri="/stream"; stream.method=HTTP_GET; stream.handler=streamHandler;
  httpd_register_uri_handler(streamServer,&stream);
  Serial.println("Canli akis: http://192.168.4.1:81/stream");
 }
}
void loop(){
 static bool lastButton=HIGH,stableButton=HIGH;
 static uint32_t changedAt=0;
 bool button=digitalRead(D1);
 if(button!=lastButton){lastButton=button;changedAt=millis();}
 if(button!=stableButton && millis()-changedAt>=40){stableButton=button;if(stableButton==LOW)takeButtonPhoto();}
 static uint32_t last=0;
 if(millis()-last>10000){Serial.printf("CAMERA=%s | Wi-Fi=%s | http://%s | Bagli cihaz=%u\n",cameraReady?"OK":"ERROR",SSID,WiFi.softAPIP().toString().c_str(),WiFi.softAPgetStationNum());last=millis();}
 delay(5);
}

