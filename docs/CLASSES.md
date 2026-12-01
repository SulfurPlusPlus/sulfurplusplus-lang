# Classes & Object-Oriented Programming (CLASSES.md)

Dokumen ini mendefinisikan OOP, deklarasi kelas, enkapsulasi, dan metode di **Sulfur++**.

---

## 1. Deklarasi Class & Constructor (`init`)

Kelas adalah tipe referensi dengan dukungan konstruktor `init` dan metode:

```sfpp
class User {
    str name;
    int_64 age;

    seq init(name: str, age: int_64) {
        this.name = name;
        this.age = age;
    }

    seq greet() {
        Terminal.Out("Hello " + this.name);
    }
}
```

### Penggunaan Instans Kelas:
```sfpp
dyn user = new User("Lutfi", 21);
user.greet();
```

Konstruktor boleh ditulis `seq init(...)` atau `seq ClassName(...)` — keduanya
setara. Kelas tanpa konstruktor tetap dapat diinstansiasi.

### Pewarisan (Inheritance)

```sfpp
class Animal {
    name;
    seq Animal(n) { this.name = n; }
    seq speak() { return this.name + " makes a sound"; }
}

class Dog : Animal {
    seq Dog(n) { this.name = n; }
    seq speak() { return this.name + " barks"; }   // override
}
```

Metode turunan menimpa metode induk dengan nama sama. Metode yang diwarisi tetap
dapat membaca field milik objek turunan lewat `this`.

### Struct Literal

```sfpp
struct Point { x: int_32; y: int_32; }
dyn p = Point { x: 10, y: 20 };
```

---

## 2. Access Visibility Modifiers

Sulfur++ menyediakan kontrol akses enkapsulasi secara tegas:

* `pub`: Dapat diakses dari luar class/modul.
* `private`: Hanya dapat diakses dari dalam class saat ini.
* `protected`: Dapat diakses dari class saat ini dan subclass turunan.

```sfpp
pub class User {
    pub let name: str;
    private let password: str;
    protected let id: int_64;

    init(name: str, password: str, id: int_64) {
        this.name = name;
        this.password = password;
        this.id = id;
    }
}
```
