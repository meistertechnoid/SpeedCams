// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD
// (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) Emulator only. ABI
// declarations and dispatcher layout from rhmiapp/nbt_aad_app.cpp. Tested with
// the IDEmu F30 007_051_002 image. Do not deploy to a vehicle.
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
};
class Parcel {
  unsigned char data[32];

public:
  explicit Parcel(bool);
  ~Parcel();
};
class TextID {
  unsigned id, type;

public:
  explicit TextID(unsigned);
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
class PluginApp {
public:
  void setProperty(unsigned, unsigned, const Parcel &);
  void updateModel(unsigned, const DataTableBase &);
  void updateModel(unsigned, const TextID &);
  PluginApp(IDispatcher &, BasicString<char>, unsigned, unsigned,
            RHMIInterfaceVersion, const Bundle &, const Bundle &);
  bool onInit();
  void updateModel(unsigned, const BasicString<char> &);
  void post(Runnable *, unsigned);
};
} // namespace bmw
using namespace bmw;
static PluginApp *app;
static void *vt[36];
static void *taskvt[5];
static void **task = taskvt + 2;
static void noop(void *) {}
static void tick(void *) {
  if (!app)
    return;
  static unsigned n;
  char text[48];
  snprintf(text, sizeof(text), "SpeedCam %u", ++n);
  app->updateModel(163, BasicString<char>(text));
  Map<unsigned, Variant> cells;
  DataTableBase table(&cells, 1);
  unsigned id = 100 + n % 60;
  Variant &v = cells[0u];
  delete v.value;
  v.value = new Variant::Cell(id);
  app->updateModel(181, table);
  app->updateModel(3, TextID(id));

  if (n == 1)
    app->setProperty(180, 1, Parcel(true));
  fprintf(stderr, "SC tick %s\n", text);
  app->post(reinterpret_cast<Runnable *>(&task), 1000);
}
static bool init(PluginApp *self) {
  bool result = self->onInit();
  fprintf(stderr, "SC init %d\n", result);
  if (result)
    self->post(reinterpret_cast<Runnable *>(&task), 1000);
  return result;
}
static PluginApp *create(IDispatcher &d, const char *name, const Bundle &p,
                         const Bundle &c) {
  void *m = ::operator new(512);
  memset(m, 0, 512);
  app = new (m) PluginApp(d, BasicString<char>(name), 1, 0, V1, p, c);
  void ***v = (void ***)app;
  memcpy(vt, *v - 2, sizeof(vt));
  vt[24] = (void *)init;
  *v = vt + 2;
  taskvt[2] = taskvt[3] = (void *)noop;
  taskvt[4] = (void *)tick;
  return app;
}
static void destroy(void *ptr) {
  app = 0;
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
Info pluginAppInfo = {1, 0, "SpeedCam", "PadTest", 1, create, destroy};
}
