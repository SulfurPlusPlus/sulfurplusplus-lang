Product Requirement Document (PRD) — Revisi Akhir
Fitur: Embedded /emulated/sfpp/ Resource System & Script-Driven sfpp --init
1. Tujuan (Objective)

Memigrasikan logika interactive prompt inisialisasi proyek (sfpp --init) yang tadinya tersemat keras dalam C++ (src/tools/combust.cpp) menjadi sebuah skrip murni Sulfur++ (run-init.sfpp). Skrip ini akan dimuat sebagai sumber daya binaan via C++ header (menggunakan xxd), difasilitasi dengan Virtual File System (VFS) pada runtime interpreter.
2. Batasan (Guardrails)

    TIDAK OOT: Semua standar library (std/) tetap berjalan di luar VFS. VFS hanya diaplikasikan pada namespace statis /emulated/sfpp/.

    Eksekusi Akhir: Pembuatan fisik file/direktori proyek dan inisiasi modul (misal .git) akan tetap diproses oleh C++, skrip VFS hanya bertugas memandu masukan (prompts).

    Pembersihan: Menghapus seluruh alur input prompt dari combust.cpp tanpa membuang fungsi arg-parsing lainnya.

3. Komponen Sistem saat ini
a. cmake/generate_embedded.cmake

    Fungsi: Skrip yang otomatis mengemas file dari resources/emulated/sfpp/ ke C++ header. Mengandalkan CLI xxd (membuat representasi byte-array).

    Aksi diperlukan: Mengatur CMake root CMakeLists.txt untuk memastikan target header berjalan saat kompilasi target combust dan sfpp.

b. resources/emulated/sfpp/run-init.sfpp

    Fungsi: Teks antarmuka inisiasi. Mengambil masukan user (6 tahapan), dan menuliskannya sebagai file sementara pada namespace VFS /emulated/sfpp/... (mis. init-name, init-dir).

    Aksi diperlukan: Tidak perlu modifikasi lebih lanjut untuk fase pertama ini, kode ini sudah sangat baik.

4. Breakdown Tugas Eksekusi (Task Breakdown)

    Modifikasi Inti Interpreter (VFS Support)

        Berkas: include/interpreter.hpp & src/core/interpreter.cpp.

        Tindakan:

            Sisipkan peta memori: std::unordered_map<std::string, std::string> virtualFiles_;

            Tambahkan fungsi pendaftaran: void registerVirtualFile(const std::string& path, const std::string& content);

            Inisialisasi Virtual File dengan memanggil peta biner dari embedded_resources.hpp (misalnya mapping variabel resource_0_run_init_sfpp).

    Penyesuaian File I/O dan Resolusi Import

        Berkas: src/core/interpreter.cpp (khususnya fungsi execImport dan I/O builtins seperti io_readfile).

        Tindakan: Ubah fungsi-fungsi tersebut untuk memeriksa virtualFiles_ apabila permintaan path diawali dengan /emulated/sfpp/. Pastikan pembacaan bisa memintas (Bypass) I/O file ke disk (misalnya file stream std::ifstream).

    Refactor combust.cpp

        Berkas: src/tools/combust.cpp.

        Tindakan:

            Ubah alur initProject() agar memanggil:
            interp.runFile("/emulated/sfpp/run-init.sfpp")

            Tarik nilai kembali dari file sementara di VFS (seperti /emulated/sfpp/init-name) ke C++.

            Instruksikan C++ untuk membuat direktori di jalur sistem operasi berdasarkan data yang ditarik dari memori tersebut.
