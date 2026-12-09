# kv

Una base de datos clave-valor mínima escrita en C17, con persistencia en disco, comandos por línea de órdenes y un hilo de autoguardado. Es un proyecto de aprendizaje inspirado en Redis, sin dependencias externas: solo la libc y POSIX.

```
$ ./kv datos.db
cargadas 0 entradas de datos.db
kv> SET lenguaje C
OK
kv> SET frase hola que tal
OK
kv> GET frase
hola que tal
kv> KEYS
frase
lenguaje
kv> EXPORT sort -r
lenguaje
frase
kv> QUIT
```

## Características

- Tabla hash propia con encadenamiento, hash FNV-1a y rehash automático cuando se supera un factor de carga de 0,75.
- Tipo opaco: solo `tabla.c` conoce la estructura interna, el resto usa la interfaz de `tabla.h`.
- Copia profunda de claves y valores, sin fugas de memoria.
- Guardado atómico: se escribe en `fichero.tmp` con `write` y después se hace `rename`, así un corte a mitad nunca deja el fichero bueno roto.
- Carga con `read` por trozos, tolera líneas corruptas y una última línea sin salto de línea.
- `EXPORT` lanza otro programa con `fork`, `pipe`, `dup2` y `execvp`, y le pasa las claves por la entrada estándar.
- Ctrl+C no mata el proceso: un manejador con `sigaction` activa una bandera, el programa guarda y sale con código 0.
- Hilo de autoguardado cada 5 segundos, con un mutex sobre la tabla y una bandera atómica para pararlo.
- La señal SIGINT se bloquea en el hilo auxiliar para que solo la reciba el hilo principal.

## Requisitos

- Linux o macOS, con `gcc` y `make`.
- Para los sanitizers hace falta un gcc o clang reciente.

## Compilar y ejecutar

```
make            # compila ./kv
make test       # compila y ejecuta los tests
make clean      # borra build/ y ./kv
./kv [fichero]  # por defecto usa datos.db
```

Por defecto se compila con AddressSanitizer y UndefinedBehaviorSanitizer. Para comprobar condiciones de carrera entre hilos:

```
make clean
mkdir -p build
make SAN=-fsanitize=thread
```

## Comandos

| Comando | Respuesta |
| --- | --- |
| `SET clave valor con espacios` | `OK`. El valor es todo lo que va después de la clave |
| `GET clave` | El valor, o `(nil)` si no existe |
| `DEL clave` | `1` si la borró, `0` si no existía |
| `COUNT` | Número de claves |
| `KEYS` | Las claves ordenadas, una por línea, o `(vacia)` |
| `EXPORT programa args...` | Envía las claves ordenadas a la entrada de ese programa |
| `QUIT` | Guarda y sale |

Errores: `ERR sintaxis` si faltan o sobran argumentos o el valor contiene un tabulador, `ERR comando desconocido` si el comando no existe y `ERR respuesta demasiado larga` si no cabe en el buffer.

## Formato del fichero

Una entrada por línea, con la clave y el valor separados por un tabulador:

```
lenguaje	C
frase	hola que tal
```

## Estructura del proyecto

```
include/
    tabla.h       interfaz de la tabla hash (tipo opaco)
    comandos.h    intérprete de una línea de comandos
    almacen.h     guardar y cargar del disco
src/
    tabla.c       tabla hash con rehash
    comandos.c    parser y ejecución de comandos
    almacen.c     E/S de bajo nivel con open, read, write y rename
    main.c        bucle principal, EXPORT, señales e hilo de autoguardado
test/
    test.h        macros CHECK y CHECK_STR
    test_main.c   1064 comprobaciones sobre tabla, comandos y almacén
```

## Tests

`make test` ejecuta 1064 comprobaciones: inserción de mil claves con rehash forzado, copia profunda, sustitución y borrado, todos los comandos y sus errores, un buffer de salida demasiado pequeño y un guardado y una carga de 300 entradas.

El código compila sin avisos con `-std=c17 -Wall -Wextra -pedantic` y pasa los tests sin errores de AddressSanitizer ni UndefinedBehaviorSanitizer. Con ThreadSanitizer no se detectan condiciones de carrera.

## Qué aprendí construyéndolo

- Por qué un tipo opaco obliga a diseñar bien la interfaz: el intérprete de comandos y el almacén solo pueden usar `tabla_recorrer` con una función de retorno.
- Que `strdup` no existe en C17 puro y que `_POSIX_C_SOURCE` tiene que ir antes de cualquier `#include`.
- Que el buffer de `stdout` se duplica al hacer `fork`, y por eso hace falta `fflush` antes.
- Que `write` puede escribir menos de lo pedido y `read` puede devolver trozos.
- Cómo repartir señales entre hilos con `pthread_sigmask`.

## Licencia

MIT. Consulta el fichero `LICENSE`.
