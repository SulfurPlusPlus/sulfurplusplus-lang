# Generics Specification (GENERICS.md)

Dokumen ini mendefinisikan tipe dan fungsi generik (parameterized types) di **Sulfur++**.

---

## 1. Fungsi Generik (Generic Functions)

```sfpp
seq identity<T>(value: T) -> T {
    return value;
}

dyn num = identity<int_64>(42);dyn text = identity("hello");// Inferred type T = str
```

---

## 2. Struct Generik (Generic Structs)

```sfpp
struct Pair<T, U> {
    first: T;
    second: U;
}

// Inisialisasi
Pair<int_64, str> pair = Pair {
    first: 10, 
    second: "hello" 
};
```
