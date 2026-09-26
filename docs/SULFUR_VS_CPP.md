# Sulfur++ vs C++: Perbandingan Arsitektur

Dokumen ini menjelaskan perbedaan utama antara **Sulfur++** dan **C++** tradisional, khususnya dalam konteks pengembangan firmware mikrokontroler (ESP32, Arduino, Raspberry Pi Pico).

---

## Perbedaan Utama

### 1. Tidak Ada Compilation Wait (Live Reload / REPL)

**C++**

Setiap kali kamu mengubah satu baris kode di mikrokontroler (ESP32/Arduino), kamu harus **re-compile seluruh proyek** dan **re-flash firmware** ke chip. Proses ini memakan waktu **10–30 detik** atau lebih, tergantung ukuran proyek dan kecepatan flash.

```cpp
// C++: Edit → Compile → Flash → Test → Repeat
void setup() {
    pinMode(13, OUTPUT);
    digitalWrite(13, HIGH);  // ubah ini...
                             // lalu tunggu 15-30 detik
}
```

**Sulfur++**

Berkat arsitektur **Interpreted + JIT**, kamu bisa melakukan **Hot Reload** via Serial/Wi-Fi. Kode langsung ter-update di perangkat dalam hitungan **milidetik** tanpa perlu re-flash chip.

```sulfurpp
// Sulfur++: Edit → Save → Instant Update
seq setup() {
    hal.GPIO(13).write(hal.State.High)  // ubah ini...
    // langsung jalan di perangkat!
}
```

> Arsitektur ini memungkinkan loop development yang bahkan lebih cepat dari MicroPython, karena Sulfur++ menggunakan LLVM JIT untuk kompilasi native pada hot path sambil tetap menjaga interpreted flexibility untuk cold path.

---

### 2. Manajemen Memori yang Ringkas & Safe

**C++**

Membutuhkan alokasi memori manual (`new`/`delete`), manajemen pointer yang rentan **dangling pointer/leak**, atau sintaks smart pointer yang panjang (`std::unique_ptr`, `std::shared_ptr`).

```cpp
// C++: Manual memory management — rawan bug
Sensor* sensor = new Sensor();
// ... 50 baris kode ...
// Lupa delete? Memory leak!
// Delete dua kali? Crash!
// Dangling pointer? Undefined behavior!
delete sensor;  // Harus ingat, harus benar tempatnya
```

**Sulfur++**

Memiliki **Scope-Based Auto Clean** bawaan tanpa Garbage Collector (GC) yang berat, sehingga RAM tetap bersih secara otomatis tanpa aturan borrow checker yang kompleks.

```sulfurpp
// Sulfur++: Automatic cleanup on scope exit
seq readSensor() {
    dyn sensor = new Sensor()  // otomatis dibersihkan saat keluar scope
    return sensor.data
    // sensor otomatis dialokasikan kembali — tidak perlu delete
}
```

> Sulfur++ menggabungkan keuntungan RAII dari C++ (performa) dengan kesederhanaan memory management dari bahasa managed, tanpa overhead GC yang menghabiskan RAM di perangkat embedded.

---

### 3. Standard Library yang Battery-Included & Modern

**C++**

Membutuhkan pengerjaan manual dan konfigurasi build system (CMake/Makefiles) yang rumit hanya untuk memasang library JSON, Wi-Fi, atau lainnya. Di mikrokontroler, library harus di-integrasikan secara manual ke dalam toolchain board-specific.

```cpp
// C++: Konfigurasi CMake ribet untuk library eksternal
//CMakeLists.txt
find_package(ArduinoJson REQUIRED)
target_link_libraries(my_firmware PRIVATE ArduinoJson::ArduinoJson)
// ... plus manual library management untuk WiFi, HTTP, dsb.
```

**Sulfur++**

Sudah menyediakan modul siap pakai secara bawaan:

#### `std/vfs` — In-Memory Virtual Filesystem

Storage virtual di RAM untuk proses I/O yang super cepat dan menghemat umur flash memory (penting untuk perangkat yang melakukan logging atau caching intensif).

```sulfurpp
import std/vfs;

// Tulis ke memori virtual (RAM), tidak menyentuh flash
vfs.write("/cache/last_state.json", '{"temp": 25.6}');

// Baca kembali — langsung dari RAM
dyn cached = vfs.read("/cache/last_state.json");
// Flush ke filesystem riil hanya saat benar-benar perlu
vfs.flush();
```

#### `std/hal` — Hardware Abstraction Layer Universal

Sintaks GPIO/I2C/SPI yang **sama persis** di ESP32, Arduino, maupun Raspberry Pi Pico. Tidak perlu menulis kode berbeda untuk setiap board.

```sulfurpp
import std/hal;

// Kode ini sama persis di ESP32, Arduino, dan Pi Pico:
dyn led = hal.GPIO(13, hal.PinMode.Output);led.write(hal.State.High);

dyn i2c = hal.I2C(0);dyn data = i2c.readRegister(0x48, 0x00);```

#### `std/ffi` — Foreign Function Interface

Panggilan kode/header C++ secara langsung **tanpa glue code** rumit. FFI menggunakan LLVM JIT dan `dlsym` untuk mengeksekusi fungsi C/C++ langsung di CPU dengan overhead minimal.

```sulfurpp
import std/ffi;

// Load shared library langsung
dyn lib = ffi.load("libdht.so");
// Resolve symbol dan panggil
dyn func = lib.sym("readTemp");dyn result = ffi.callFloat(func, [14]);// pin GPIO14

// Atau gunakan loadHeader untuk mencari library dari nama header
dyn dht = ffi.loadHeader("DHT.h");// coba libDHT.so, DHT.so, etc.
```

---

### 4. Sintaks Ringkas dengan Keyword Unik (`seq`)

**C++**

Terlalu verbose dan kaku dengan penulisan tipe data berulang (boilerplate code).

```cpp
// C++: Banyak boilerplate dan anotasi tipe
std::vector<int> filter_even(std::vector<int> data) {
    std::vector<int> result;
    for (int i = 0; i < data.size(); i++) {
        if (data[i] % 2 == 0) {
            result.push_back(data[i]);
        }
    }
    return result;
}
```

**Sulfur++**

Menggunakan ekspresi yang bersih ala Python/Lua dan menggunakan keyword **`seq`** untuk blok fungsi/rutin, sehingga penulisan kode jauh lebih ekspresif.

```sulfurpp
// Sulfur++: Ringkas, dinamis, ekspresif
seq filter_even(list) {
    if (list.len() == 0) return [];
    dyn first = list[0];    dyn rest = list.slice(1);    if (first % 2 == 0) {
        return [first] + filter_even(rest);
    }
    return filter_even(rest);
}

// Closure yang ringkas dengan `seq`
dyn double = seq(x) => x * 2;list numbers = [1, 2, 3, 4, 5].map(double);```

---

## Tabel Komparasi Singkat

| Fitur | C++ | Python (MicroPython) | Sulfur++ |
|---|---|---|---|
| **Kecepatan Eksekusi** | Native (Sangat Cepat) | Lambat | Mendekati C++ (LLVM JIT) |
| **Development Loop** | Slow (Must Re-flash) | Fast (Interpreted) | Ultra-Fast (Live Reload/REPL) |
| **Sintaks & DX** | Verbose & Kaku | Sangat Ringkas | Ringkas & Clean (`seq`, dynamically typed feel) |
| **Manajemen Hardware** | Beda Board, Beda Library | Terbatas | Universal `std/hal` |
| **Virtual Storage** | Harus Bikin Manual | Tidak Ada | Native `std/vfs` (In-RAM Storage) |
| **Memory Management** | Manual (`new`/`delete`) | Garbage Collector (berat) | Scope-Based Auto Clean (ringan) |
| **FFI ke C/C++** | Manual glue code | Terbatas | Langsung via `std/ffi` (JIT native call) |
| **Standard Library** | CMake-dependent | Terbatas | Battery-Included (`std/*`) |

---

## Kesimpulan

Sulfur++ dirancanakan khusus untuk pengembangan firmware embedded yang iteratif dan produktif. Dengan fitur-fitur berikut:

- **Live Reload tanpa compilation wait**
- **Memory management otomatis tanpa GC berat**
- **Standard library terintegrasi penuh (`std/vfs`, `std/hal`, `std/ffi`)**
- **Sintaks ringkas dengan keyword `seq`**

Sulfur++ memberikan pengalaman pengembangan yang jauh lebih cepat dan nyaman dibanding C++ tradisional, sambil mempertahankan performa yang mendekati native melalui LLVM JIT. Cocok untuk prototipe cepat, pengembangan iteratif, dan produksi pada mikrokontroler terbatas sumber daya.
