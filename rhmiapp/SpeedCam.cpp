// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD
// (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) Experimental ABI
// declarations and dispatcher layout from rhmiapp/nbt_aad_app.cpp. Tested with
// the IDEmu F30 007_051_002 image. Hardware validation pending.
#include "diagnostics.hpp"
#include "gps.hpp"
#ifdef SC_LIVE
#include "display.hpp"
#include "gps_client.hpp"
#include "usb_log.hpp"
#include "overlay_safety.hpp"
#include "cds_parse.hpp"
#include <pthread.h>
#endif
#ifdef SPEEDCAM_CAMERA_DEMO
#include "preferences.hpp"
#endif
#ifdef SPEEDCAM_RENDER_TEST
#include "../tools/emulator/render_loader.hpp"
#elif defined(SPEEDCAM_IDEMU_TITLE)
#include "../tools/emulator/title.hpp"
#endif
#include <new>
#include <stdio.h>
#include <string.h>
namespace bmw {
class IDispatcher;
class Bundle;
class Runnable;
enum RHMIInterfaceVersion { V1 = 1 };
template <typename T> class BasicString {
  T *data;

public:
  BasicString(const T *);
  ~BasicString();
  const T *raw() const { return data; }
};
class Parcel {
  unsigned char data[32];

public:
  explicit Parcel(bool);
  explicit Parcel(int);
  explicit Parcel(unsigned);
  ~Parcel();
};
class TextID {
  unsigned id, type;

public:
  explicit TextID(unsigned);
};
class ImageID {
  unsigned id, type;

public:
  explicit ImageID(unsigned);
};
class Variant {
public:
  struct Base {
    virtual ~Base() {}
    virtual int type() const = 0;
    virtual Base *clone() const = 0;
  };
  struct Cell : Base {
    TextID v;
    explicit Cell(unsigned n) : v(n) {}
    int type() const { return 0x28; }
    Base *clone() const { return new Cell(*this); }
  };
  ~Variant();
  Base *value;
};
template <class K, class V> class Map {
  void *t;
  unsigned size, count;
  void *free, *blocks;
  unsigned blockSize;

public:
  Map() : t(0), size(17), count(0), free(0), blocks(0), blockSize(10) {}
  ~Map();
  V &operator[](const K &);
};
class DataTableBase {
  unsigned char data[16];

public:
  DataTableBase(Map<unsigned, Variant> *, unsigned);
};
template<typename R, typename A,typename B,typename C,typename D> struct Delegate {
  void* object;
  R (*stub)(void*,A);
};
typedef Delegate<bool,const Parcel&,void,void,void> ActionDelegate;
typedef Delegate<bool,const BasicString<unsigned short>&,void,void,void> CdsDelegate;
class PluginApp {
public:
  void addHandler(unsigned,const ActionDelegate&);
  void setProperty(unsigned, unsigned, const Parcel &);
  void updateModel(unsigned, const DataTableBase &);
  void updateModel(unsigned, const TextID &);
  void updateModel(unsigned, const ImageID &);
  void updateModel(unsigned, bool);
  void cdsAddPropertyChangedEventHandler(BasicString<char>&, unsigned, const CdsDelegate&);
  PluginApp(IDispatcher &, BasicString<char>, unsigned, unsigned,
            RHMIInterfaceVersion, const Bundle &, const Bundle &);
  bool onInit();
  void onFinalize();
  void updateModel(unsigned, const BasicString<char> &);
  void updateModel(unsigned, const BasicString<unsigned short> &);
  void post(Runnable *, unsigned);
};
} // namespace bmw
using namespace bmw;
static PluginApp *app;
static bool running;
#ifdef SPEEDCAM_IDEMU_TITLE
static bool nativeReady;
#endif
#ifdef SPEEDCAM_CAMERA_DEMO
#include "menu.hpp"
#endif
#ifdef SC_LIVE
static pthread_mutex_t safetyLock = PTHREAD_MUTEX_INITIALIZER;
static safety::State safetyState;
static bool safetySubscribed;
static bool callLine[2];
static bool safetyBlockedLocked() {
  return safetyState.camera || safetyState.pdc || safetyState.call || safetyState.critical;
}
static void safetyWriteLocked() {
  safetyState.stamp = scdiag::now();
  safetyState.blocked = safetyBlockedLocked();
  char line[160];
  safety::format(line, sizeof(line), safetyState);
  safety::writeFile(safety::file, line);
}
static void safetyPublish() {
  pthread_mutex_lock(&safetyLock);
  if(scdiag::now()-safetyState.stamp>safety::maxAgeMs) safetyState.gear=0;
  safetyWriteLocked();
  pthread_mutex_unlock(&safetyLock);
}
static bool onGraphicalContext(void*, const BasicString<unsigned short>& value) {
  std::string text = cds::utf8(value.raw());
  int vc = cds::intField(text.c_str(), "visibleContext", -1);
  std::string widget = cds::strField(text.c_str(), "widgetType");
  std::string title = cds::strField(text.c_str(), "menuTitle");
  bool camera = safety::isCamera(vc);
  bool critical = safety::isCritical(vc, widget.c_str(), title.c_str());
  pthread_mutex_lock(&safetyLock);
  bool changed = safetyState.context != vc || safetyState.camera != camera || safetyState.critical != critical;
  safetyState.context = vc;
  safetyState.camera = camera;
  safetyState.critical = critical;
  safetyState.ready = 1;
  safetyWriteLocked();
  pthread_mutex_unlock(&safetyLock);
  if (changed)
    scdiag::log("safety context=%d camera=%d critical=%d widget=%s title=%s", vc, camera ? 1 : 0,
                critical ? 1 : 0, widget.c_str(), title.c_str());
  return true;
}
static bool onGearChanged(void*, const BasicString<unsigned short>& value) {
  const std::string text=cds::utf8(value.raw());
  const int gear=cds::intField(text.c_str(),"gear",0);
  pthread_mutex_lock(&safetyLock);
  safetyState.gear=(gear>=1 && gear<=12)?gear:0;
  safetyWriteLocked();
  pthread_mutex_unlock(&safetyLock);
  scdiag::log("CDS driving.gear=%d",gear);
  return true;
}
static bool onPdcChanged(void*, const BasicString<unsigned short>& value) {
  std::string text = cds::utf8(value.raw());
  int pdc = cds::intField(text.c_str(), "PDCStatus", -1);
  if (pdc < 0) {
    for (size_t i = 0; i < text.size(); ++i)
      if (text[i] >= '0' && text[i] <= '9') { pdc = atoi(text.c_str() + i); break; }
  }
  pthread_mutex_lock(&safetyLock);
  bool active = pdc == 1;
  bool changed = safetyState.pdc != active;
  safetyState.pdc = active;
  safetyState.ready = 1;
  safetyWriteLocked();
  pthread_mutex_unlock(&safetyLock);
  if (changed) scdiag::log("safety pdc=%d", pdc);
  return true;
}
static bool onCallChanged(int line, const BasicString<unsigned short>& value) {
  std::string text = cds::utf8(value.raw());
  bool active = cds::callActive(text.c_str());
  pthread_mutex_lock(&safetyLock);
  callLine[line] = active;
  bool was = safetyState.call;
  bool now = callLine[0] || callLine[1];
  safetyState.call = now;
  safetyState.ready = 1;
  safetyWriteLocked();
  pthread_mutex_unlock(&safetyLock);
  if (was != now) scdiag::log("safety call=%d", now ? 1 : 0);
  return true;
}
static bool onCall0(void*, const BasicString<unsigned short>& v) { return onCallChanged(0, v); }
static bool onCall1(void*, const BasicString<unsigned short>& v) { return onCallChanged(1, v); }
static void subscribeSafety(PluginApp *self) {
  if (safetySubscribed || !self) return;
  safetySubscribed = true;
  pthread_mutex_lock(&safetyLock);
  safetyState.ready = 1;
  safetyWriteLocked();
  pthread_mutex_unlock(&safetyLock);
  BasicString<char> gear("driving.gear");
  CdsDelegate dg = {self, &onGearChanged};
  self->cdsAddPropertyChangedEventHandler(gear, 0, dg);
  scdiag::log("CDS driving.gear subscribed");
  BasicString<char> ctx("hmi.graphicalContext");
  CdsDelegate dc = {self, &onGraphicalContext};
  self->cdsAddPropertyChangedEventHandler(ctx, 0, dc);
  BasicString<char> pdc("sensors.PDCStatus");
  CdsDelegate dp = {self, &onPdcChanged};
  self->cdsAddPropertyChangedEventHandler(pdc, 0, dp);
  BasicString<char> c0("communication.callStatus0");
  CdsDelegate d0 = {self, &onCall0};
  self->cdsAddPropertyChangedEventHandler(c0, 0, d0);
  BasicString<char> c1("communication.callStatus1");
  CdsDelegate d1 = {self, &onCall1};
  self->cdsAddPropertyChangedEventHandler(c1, 0, d1);
  scdiag::log("safety subscribed");
}
#endif
static unsigned n;
#ifdef SC_LIVE
static const unsigned kTickMs=200;
#else
static const unsigned kTickMs=1000;
#endif
static void *vt[36];
static void *taskvt[5];
static void **task = taskvt + 2;
static void noop(void *) {}
static void tick(void *) {
  if (!running || !app)
    return;
#ifdef SPEEDCAM_CAMERA_DEMO
#ifdef SC_LIVE
  if (!safetySubscribed) subscribeSafety(app);
  else safetyPublish();
  gps::poll();
#endif
  ui::refresh(++n);
#else
  char text[48];
  snprintf(text, sizeof(text), "SpeedCam %u", (++n) % 60);
#endif
#ifdef SPEEDCAM_IDEMU_TITLE
#ifdef SPEEDCAM_RENDER_TEST
  if (nativeReady) speedcam::update(n);
#endif
#endif
#ifndef SPEEDCAM_CAMERA_DEMO
  app->updateModel(163, BasicString<char>(text));
#endif
  unsigned sec=n;
#ifdef SC_LIVE
  sec=(n+4)/5;
#endif
  bool legacy = true;
#ifdef SC_LIVE
  legacy = (n==1 || n%5==1);
#endif
  if (legacy) {
    Map<unsigned, Variant> cells;
    DataTableBase table(&cells, 1);
    unsigned id = 100 + sec % 60;
    Variant &v = cells[0u];
    delete v.value;
    v.value = new Variant::Cell(id);
    app->updateModel(181, table);
#ifdef SPEEDCAM_IDEMU_TITLE
    if (!nativeReady)
#endif
      app->updateModel(3, TextID(id));
  }

  if (n == 1)
    app->setProperty(180, 1, Parcel(true));
  if (!running || !app) return;
  app->post(reinterpret_cast<Runnable *>(&task), kTickMs);
}
static bool init(PluginApp *self) {
#ifdef SPEEDCAM_CAMERA_DEMO
  if(!running) ui::setup(self);
#endif
  bool result = self->onInit();
  scdiag::log("init result=%d running=%d",result,running);
#if defined(SPEEDCAM_IDEMU_TITLE) && !defined(SPEEDCAM_RENDER_TEST)
  if (result && running && self==app) nativeReady=speedcam::beginSession();
#endif
  if (result && !running && self == app) {
#ifdef SPEEDCAM_IDEMU_TITLE
#ifdef SPEEDCAM_RENDER_TEST
    nativeReady = speedcam::registerPad();
#else
    nativeReady = speedcam::beginSession();
#endif
#ifdef SPEEDCAM_ABI_TRACE
    FILE *trace = fopen("/dev/shmem/SpeedCam.abi", "w");
    if (trace) {
      fprintf(trace, "SCABI %d\n", nativeReady);
      fclose(trace);
    }
#endif
#endif
    running = true;
#ifdef SC_LIVE
    scusb::start();
#endif
#ifdef SPEEDCAM_CAMERA_DEMO
    ui::start();
#endif
    n = 0;
    self->post(reinterpret_cast<Runnable *>(&task), kTickMs);
  }
  return result;
}
static void stop() {
  running = false;
#ifdef SC_LIVE
  scusb::stop();
  remove(safety::file);
#endif
#ifdef SPEEDCAM_IDEMU_TITLE
#ifdef SPEEDCAM_RENDER_TEST
  speedcam::detach();
#else
  speedcam::endSession();
#endif
  nativeReady = false;
#endif
}
static void finalize(PluginApp *self) {
  scdiag::log("finalize");
  if (self == app) stop();
  self->onFinalize();
}
static PluginApp *create(IDispatcher &d, const char *name, const Bundle &p,
                         const Bundle &c) {
#ifdef SC_LIVE
  scdiag::log("create version=0.7.15 build=%s ipc=0x%08X uid=%d",gps::buildId,gps::version,int(getuid()));
#else
  scdiag::log("create version=0.7.15 build=%s ipc=0x%08X",gps::buildId,gps::version);
#endif
  void *m = ::operator new(512);
  memset(m, 0, 512);
  app = new (m) PluginApp(d, BasicString<char>(name), 1, 0, V1, p, c);
  void ***v = (void ***)app;
  memcpy(vt, *v - 2, sizeof(vt));
  vt[24] = (void *)init;
  vt[25] = (void *)finalize;
  *v = vt + 2;
  taskvt[2] = taskvt[3] = (void *)noop;
  taskvt[4] = (void *)tick;
  return app;
}
static void destroy(void *ptr) {
  scdiag::log("destroy");
  if (ptr == app) {
    stop();
    app = 0;
  }
  if (ptr)
    ((void (*)(void *))(*(void ***)ptr)[1])(ptr);
}
extern "C" {
struct Info {
  unsigned short major, minor;
  const char *name, *vendor;
  unsigned api;
  PluginApp *(*factory)(IDispatcher &, const char *, const Bundle &,
                        const Bundle &);
  void (*release)(void *);
};
Info pluginAppInfo = {1, 0, "SpeedCam", "SpeedCam", 1, create, destroy};
}
