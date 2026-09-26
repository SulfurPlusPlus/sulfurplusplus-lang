Berdasarkan struktur folder aktual yang baru saja kamu tampilkan (terutama keberadaan file cmake/generate_embedded.cmake, file skrip di resources/emulated/sfpp/run-init.sfpp, dan tool CLI di src/tools/combust.cpp), berikut adalah kelanjutan Product Requirement Document (PRD) yang lebih mendalam dan spesifik agar siap dieksekusi tanpa keluar jalur (scope creep).
Product Requirement Document (PRD) — Lanjutan
Fitur: Embedded /emulated/sfpp/ Resource System & Script-Driven sfpp --init
5. Detail Integrasi Komponen Eksisting

    CMake & Resource Generation (cmake/generate_embedded.cmake):

        Skrip CMake bertugas membaca isi direktori resources/emulated/sfpp/ (termasuk run-init.sfpp) dan mengubahnya menjadi file header C++ (embedded_resources.hpp) menggunakan utilitas sistem seperti xxd atau skrip kustom agar terkompilasi langsung ke dalam binary sfpp.

    Virtual File System (VFS) pada Interpreter (include/interpreter.hpp & src/core/interpreter.cpp):

        Menyediakan struktur peta data virtual (std::unordered_map<std::string, std::string> virtualFiles_) di dalam kelas Interpreter.

        Memetakan path absolut ber-prefix /emulated/sfpp/ ke isi string file sumber yang di-embed secara statis.

    Refactor initProject() di src/tools/combust.cpp:

        Menghapus blok kode CLI interaktif lama yang tertulis hardcoded di C++.

        Menggantinya dengan pemanggilan interpreter yang mengeksekusi /emulated/sfpp/run-init.sfpp secara langsung ketika argumen --init dipanggil.

6. Rencana Tugas Eksekusi (Step-by-Step Task Breakdown)

    Task 1: Konfigurasi CMake untuk Header Embedding

        Pastikan CMakeLists.txt memanggil cmake/generate_embedded.cmake untuk men-generate embedded_resources.hpp sebelum target sfpp dikompilasi.

    Task 2: Implementasi VFS di Core Interpreter

        Tambahkan method registerVirtualFile(const std::string& path, const std::string& content) dan injeksikan file-file dari embedded_resources.hpp saat inisialisasi Interpreter.

        Sesuaikan fungsi import (execImport) dan pembacaan file standar agar memeriksa VFS terlebih dahulu jika path ber-prefix /emulated/sfpp/.

    Task 3: Penulisan Logika Skrip run-init.sfpp

        Melengkapi kode di dalam resources/emulated/sfpp/run-init.sfpp untuk menangani teks interaktif, meminta input nama proyek, dan mencetak pesan sambutan ala combust.

    Task 4: Pembersihan combust.cpp

        Merubah fungsi penanganan --init di main() agar menginisialisasi interpreter dan menjalankan skrip embedded alih-alih logika C++ murni.
