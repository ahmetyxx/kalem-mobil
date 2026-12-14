package com.kalem.kamera;

import android.app.Activity;
import android.os.Bundle;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.provider.Settings;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.util.concurrent.atomic.AtomicBoolean;
import org.json.JSONObject;

public class MainActivity extends Activity {
 private final AtomicBoolean active = new AtomicBoolean(false);
 private volatile HttpURLConnection connection;
 private volatile int session = 0;
 private ImageView preview;
 private TextView status;
 private Button toggle;
 private Button videoTab,photoTab,savePhoto;
 private boolean photoMode=false;
 private volatile byte[] lastPhoto;
 private byte[] exportPhoto;
 private boolean firstFrame;
 private final AtomicBoolean framePending = new AtomicBoolean(false);
 private int dp(int n) { return (int)(n * getResources().getDisplayMetrics().density); }
 @Override public void onCreate(Bundle state) {
  super.onCreate(state);
  LinearLayout layout=new LinearLayout(this); layout.setOrientation(LinearLayout.VERTICAL); layout.setFitsSystemWindows(true); layout.setPadding(dp(24),dp(30),dp(24),dp(24)); layout.setBackgroundColor(Color.rgb(17,23,28));
  TextView title=new TextView(this); title.setText("Kalem Kamera"); title.setTextSize(30); title.setTextColor(Color.WHITE); layout.addView(title);
  TextView hint=new TextView(this); hint.setText("Önce Kalem-Kamera Wi-Fi ağına bağlan.\nŞifre: kalem2026"); hint.setTextSize(16); hint.setTextColor(0xffbac8c2); hint.setPadding(0,dp(16),0,dp(12)); layout.addView(hint);
  LinearLayout tabs=new LinearLayout(this);
  videoTab=new Button(this);videoTab.setText("Video");videoTab.setAllCaps(false);
  photoTab=new Button(this);photoTab.setText("Fotoğraf");photoTab.setAllCaps(false);
  tabs.addView(videoTab,new LinearLayout.LayoutParams(0,dp(52),1));tabs.addView(photoTab,new LinearLayout.LayoutParams(0,dp(52),1));layout.addView(tabs);
  videoTab.setOnClickListener(v->changeMode(false));photoTab.setOnClickListener(v->changeMode(true));
  preview=new ImageView(this); preview.setScaleType(ImageView.ScaleType.FIT_CENTER); preview.setBackgroundColor(0xff080e12); layout.addView(preview,new LinearLayout.LayoutParams(-1,0,1));
  status=new TextView(this); status.setText("Kamera hazır olduğunda düğmeye bas."); status.setTextColor(0xffbac8c2); status.setGravity(Gravity.CENTER); status.setPadding(0,dp(16),0,dp(12)); layout.addView(status);
  toggle=new Button(this); toggle.setText("Kamerayı aç"); toggle.setAllCaps(false); toggle.setTextSize(18); toggle.setBackgroundTintList(android.content.res.ColorStateList.valueOf(0xff9ae6bd)); toggle.setTextColor(0xff10251c); layout.addView(toggle,new LinearLayout.LayoutParams(-1,dp(58)));
  savePhoto=new Button(this);savePhoto.setText("Fotoğrafı kaydet");savePhoto.setAllCaps(false);savePhoto.setEnabled(false);savePhoto.setVisibility(android.view.View.GONE);layout.addView(savePhoto);
  savePhoto.setOnClickListener(v->{if(lastPhoto!=null){exportPhoto=lastPhoto;Intent intent=new Intent(Intent.ACTION_CREATE_DOCUMENT);intent.addCategory(Intent.CATEGORY_OPENABLE);intent.setType("image/jpeg");intent.putExtra(Intent.EXTRA_TITLE,"Kalem-"+System.currentTimeMillis()+".jpg");startActivityForResult(intent,10);}});
  Button wifi=new Button(this); wifi.setText("Wi-Fi ayarları"); wifi.setAllCaps(false); layout.addView(wifi); wifi.setOnClickListener(v->startActivity(new Intent(Settings.ACTION_WIFI_SETTINGS)));
  toggle.setOnClickListener(v->{if(active.get()) stop("Yayın durduruldu."); else start();}); setContentView(layout);
 }
 private void start() {
  int id=++session; active.set(true); firstFrame=false; toggle.setText("Kamerayı kapat"); status.setText("Kameraya bağlanılıyor…");
  getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
  final boolean photo=photoMode;
  new Thread(()->{if(photo)readPhotos(id);else readStream(id);},"kalem-camera").start();
 }
 private void changeMode(boolean photo){stop("Mod değiştiriliyor…");photoMode=photo;savePhoto.setVisibility(photo?android.view.View.VISIBLE:android.view.View.GONE);preview.setImageDrawable(null);videoTab.setAlpha(photo?0.5f:1f);photoTab.setAlpha(photo?1f:0.5f);start();}
 private HttpURLConnection open(String path,int id)throws Exception{
  ConnectivityManager cm=(ConnectivityManager)getSystemService(CONNECTIVITY_SERVICE);Network wifi=null;
  for(Network n:cm.getAllNetworks()){NetworkCapabilities c=cm.getNetworkCapabilities(n);if(c!=null&&c.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)){wifi=n;break;}}
  if(wifi==null)throw new IOException("Wi-Fi bağlantısı yok");
  HttpURLConnection result=(HttpURLConnection)wifi.openConnection(new URL("http://192.168.4.1"+path));result.setConnectTimeout(5000);result.setReadTimeout(path.equals("/photo")?30000:8000);result.setUseCaches(false);result.setRequestProperty("Connection","close");
  synchronized(this){if(id!=session){result.disconnect();throw new IOException("İptal edildi");}connection=result;}return result;
 }
 private byte[] request(String path,int id)throws Exception{
  HttpURLConnection c=open(path,id);
  try{int code=c.getResponseCode();if(code!=200)throw new IOException("Kart yanıtı: "+code);try(InputStream in=c.getInputStream();ByteArrayOutputStream out=new ByteArrayOutputStream()){byte[] b=new byte[8192];int n;while((n=in.read(b))!=-1){out.write(b,0,n);if(out.size()>2*1024*1024)throw new IOException("Görüntü boyutu çok büyük");}return out.toByteArray();}}
  finally{c.disconnect();synchronized(this){if(connection==c)connection=null;}}
 }
 private void readPhotos(int id){
   long seen=0;boolean configured=false;int failures=0;
   while(active.get()&&id==session){
    String stage="durum sorgusu";
    try{
    if(!configured){stage="fotoğraf moduna geçiş";request("/mode?value=photo",id);configured=true;runOnUiThread(()->{if(id==session){toggle.setText("Fotoğraf modunu kapat");status.setText("Çekmek için kartın D1 butonuna bas.");}});}
    stage="durum sorgusu";
    JSONObject state=new JSONObject(new String(request("/status",id),java.nio.charset.StandardCharsets.UTF_8));
    long photoId=state.getLong("photoId");
    if(state.optBoolean("photoError"))runOnUiThread(()->{if(id==session)status.setText("Çekim başarısız. D1 butonuyla yeniden dene.");});
    if(photoId>0&&photoId!=seen){
     stage="fotoğraf aktarımı";
     runOnUiThread(()->{if(id==session)status.setText("Fotoğraf alınıyor…");});
     HttpURLConnection c=open("/photo",id);byte[] data;
     try{if(c.getResponseCode()!=200)throw new IOException("Fotoğraf alınamadı");String actual=c.getHeaderField("X-Photo-Id");if(actual!=null)photoId=Long.parseLong(actual);
      try(InputStream in=c.getInputStream();ByteArrayOutputStream out=new ByteArrayOutputStream()){byte[] b=new byte[8192];int n;while((n=in.read(b))!=-1){out.write(b,0,n);if(out.size()>2*1024*1024)throw new IOException("Fotoğraf çok büyük");}data=out.toByteArray();}
     }finally{c.disconnect();synchronized(this){if(connection==c)connection=null;}}
     Bitmap bitmap=BitmapFactory.decodeByteArray(data,0,data.length);if(bitmap==null)throw new IOException("Fotoğraf çözülemedi");seen=photoId;long number=photoId;
     runOnUiThread(()->{if(id==session&&active.get()){lastPhoto=data;preview.setImageBitmap(bitmap);savePhoto.setEnabled(true);status.setText("Fotoğraf #"+number+" · "+bitmap.getWidth()+" × "+bitmap.getHeight()+"\nYeni çekim için D1 butonuna bas.");}else bitmap.recycle();});
    }
    if(failures>0&&photoId==seen){runOnUiThread(()->{if(id==session)status.setText("Bağlantı yeniden kuruldu. Yeni çekim için D1'e bas.");});}
    failures=0;
    Thread.sleep(1000);
    }catch(Exception error){
     if(id!=session||!active.get())return;
     configured=false;++failures;
     String detail=stage;int attempt=failures;
     runOnUiThread(()->{if(id==session)status.setText("Bağlantı yeniden deneniyor ("+attempt+")\nAşama: "+detail+"\nKalem-Kamera ağına bağlı kal.");});
     try{Thread.sleep(1500);}catch(InterruptedException interrupted){Thread.currentThread().interrupt();return;}
    }
   }
 }
 @Override protected void onActivityResult(int requestCode,int resultCode,Intent data){super.onActivityResult(requestCode,resultCode,data);if(requestCode==10&&resultCode==RESULT_OK&&data!=null&&data.getData()!=null&&exportPhoto!=null){try(OutputStream out=getContentResolver().openOutputStream(data.getData())){if(out==null)throw new IOException("Dosya açılamadı");out.write(exportPhoto);status.setText("Fotoğraf kaydedildi. Devam etmek için kamerayı aç.");}catch(Exception e){status.setText("Kaydedilemedi: "+e.getMessage());}}exportPhoto=null;}
 private void readStream(int id) {
  HttpURLConnection local=null;
  try {
   request("/mode?value=video",id);
   URL url=new URL("http://192.168.4.1:81/stream");
   ConnectivityManager cm=(ConnectivityManager)getSystemService(CONNECTIVITY_SERVICE);
   Network wifi=null;
   for(Network n:cm.getAllNetworks()){NetworkCapabilities c=cm.getNetworkCapabilities(n);if(c!=null&&c.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)){wifi=n;break;}}
   if(wifi==null) throw new IOException("Wi-Fi bağlantısı yok");
   local=(HttpURLConnection)wifi.openConnection(url); local.setConnectTimeout(5000); local.setReadTimeout(7000);
   synchronized(this){if(id!=session)return; connection=local;}
   int code=local.getResponseCode();
   if(code!=200) throw new IOException(code==500?"Kamera modülü algılanmadı. Modülü takıp kartı yeniden başlat.":"Kamera yanıtı: "+code);
   try(InputStream input=new BufferedInputStream(local.getInputStream(),32768)) {
    ByteArrayOutputStream jpeg=new ByteArrayOutputStream(65536); int previous=-1; boolean collecting=false;
    while(active.get()&&id==session){
     int b=input.read(); if(b<0) throw new EOFException("Yayın kesildi");
     if(!collecting){if(previous==255&&b==216){jpeg.reset();jpeg.write(255);jpeg.write(216);collecting=true;}}
     else {jpeg.write(b);if(jpeg.size()>2*1024*1024)throw new IOException("Geçersiz görüntü boyutu");
      if(previous==255&&b==217){byte[] bytes=jpeg.toByteArray();Bitmap bitmap=BitmapFactory.decodeByteArray(bytes,0,bytes.length);collecting=false;
       if(bitmap!=null && !framePending.compareAndSet(false,true)) { bitmap.recycle(); } else if(bitmap!=null){runOnUiThread(()->{if(id==session&&active.get()){preview.setImageBitmap(bitmap);if(!firstFrame){firstFrame=true;status.setText("● Canlı");}}else bitmap.recycle();framePending.set(false);});}
      }
     } previous=b;
    }
   }
  }catch(Exception error){String message=error.getMessage();runOnUiThread(()->{if(id==session&&active.get())stop("Bağlanılamadı. Kalem-Kamera ağına bağlı kal.\n"+(message==null?"Bağlantıyı yeniden dene.":message));});}
  finally{if(local!=null)local.disconnect();synchronized(this){if(connection==local)connection=null;}}
 }
 private void stop(String message){active.set(false);++session;HttpURLConnection old=connection;connection=null;if(old!=null)new Thread(old::disconnect).start();toggle.setText("Kamerayı aç");status.setText(message);getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);}
 @Override protected void onStop(){super.onStop();stop("Yayın durduruldu. Açmak için düğmeye bas.");}
}

