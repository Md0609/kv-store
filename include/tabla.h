#ifndef TABLA_H
#define TABLA_H
#include <stddef.h>
#include <stdint.h>

/* Tabla hash clave -> valor (cadenas). */
typedef struct Tabla Tabla;

Tabla      *tabla_crear(size_t capacidad_inicial);     /* NULL si falla malloc; capacidad 0 -> usa 8 */
void        tabla_destruir(Tabla *t);                  /* acepta NULL */

/* Copia profunda de clave y valor. Si la clave existe, sustituye el valor.
   Si tamaño > 0.75 * capacidad, duplica la capacidad y redistribuye (rehash).
   Devuelve 0 si va bien, -1 si t/clave/valor es NULL o falla malloc (la tabla queda como estaba). */
int         tabla_poner(Tabla *t, const char *clave, const char *valor);

const char *tabla_obtener(const Tabla *t, const char *clave);   /* NULL si no está */
int         tabla_borrar(Tabla *t, const char *clave);          /* 1 si la borró, 0 si no estaba */
size_t      tabla_tamano(const Tabla *t);

/* Llama a f(clave, valor, ctx) una vez por entrada, en cualquier orden. */
void        tabla_recorrer(const Tabla *t,
                           void (*f)(const char *clave, const char *valor, void *ctx),
                           void *ctx);
#endif
