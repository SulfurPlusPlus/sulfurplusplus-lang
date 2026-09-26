# Concurrency Specification (CONCURRENCY.md)

Dokumen ini mendefinisikan model konkurensi, tugas asinkron, dan komunikasi antar thread pada **Sulfur++**.

---

## 1. Thread Spawning (`spawn`)

```sfpp
spawn {
    process_data();
}
```

---

## 2. Asynchronous Functions (`async` / `await`)

```sfpp
async seq fetchData(url: str) -> Result<Data, Error> {
    dyn response = await http.get(url);    return response;
}
```

---

## 3. Channels (`Channel<T>`)

Komunikasi antar thread menggunakan Message Passing via Channels:

```sfpp
dyn channel = Channel<int_64>();
spawn {
    channel.send(42);
}

dyn value = channel.receive();print(value);
```
