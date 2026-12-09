#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include <string.h>
#include "tabla.h"

struct Entrada {
    char *key;
    char *value;
    struct Entrada *next;
};

struct Tabla {
    size_t capacity;
    size_t size;
    struct Entrada **buckets;
};

static uint64_t calcular_hash(const char *str)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    while (*str) {
        hash ^= (unsigned char)*str++;
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

Tabla *tabla_crear(size_t capacidad_inicial)
{
    if (capacidad_inicial == 0)
        capacidad_inicial = 8;

    Tabla *t = malloc(sizeof(*t));
    if (!t)
        return NULL;

    t->buckets = calloc(capacidad_inicial, sizeof(*t->buckets));
    if (!t->buckets) {
        free(t);
        return NULL;
    }

    t->capacity = capacidad_inicial;
    t->size = 0;
    return t;
}

void tabla_destruir(Tabla *t)
{
    if (!t)
        return;

    for (size_t i = 0; i < t->capacity; i++) {
        struct Entrada *actual = t->buckets[i];
        while (actual) {
            struct Entrada *siguiente = actual->next;
            free(actual->key);
            free(actual->value);
            free(actual);
            actual = siguiente;
        }
    }

    free(t->buckets);
    free(t);
}

static int tabla_redimensionar(Tabla *t)
{
    if (t->capacity > SIZE_MAX / 2)
        return -1;

    size_t nueva_capacidad = t->capacity * 2;
    if (nueva_capacidad > SIZE_MAX / sizeof(*t->buckets))
        return -1;

    struct Entrada **nuevos_buckets =
        calloc(nueva_capacidad, sizeof(*nuevos_buckets));
    if (!nuevos_buckets)
        return -1;

    for (size_t i = 0; i < t->capacity; i++) {
        struct Entrada *actual = t->buckets[i];
        while (actual) {
            struct Entrada *siguiente = actual->next;
            size_t index = calcular_hash(actual->key) % nueva_capacidad;
            actual->next = nuevos_buckets[index];
            nuevos_buckets[index] = actual;
            actual = siguiente;
        }
    }

    free(t->buckets);
    t->buckets = nuevos_buckets;
    t->capacity = nueva_capacidad;
    return 0;
}

int tabla_poner(Tabla *t, const char *clave, const char *valor)
{
    if (!t || !clave || !valor || t->capacity == 0)
        return -1;

    size_t index = calcular_hash(clave) % t->capacity;
    for (struct Entrada *actual = t->buckets[index]; actual; actual = actual->next) {
        if (strcmp(actual->key, clave) == 0) {
            char *nuevo_valor = strdup(valor);
            if (!nuevo_valor)
                return -1;
            free(actual->value);
            actual->value = nuevo_valor;
            return 0;
        }
    }

    struct Entrada *nueva = malloc(sizeof(*nueva));
    if (!nueva)
        return -1;

    nueva->key = strdup(clave);
    nueva->value = strdup(valor);
    if (!nueva->key || !nueva->value) {
        free(nueva->key);
        free(nueva->value);
        free(nueva);
        return -1;
    }

    /* Evita overflow al comprobar el factor de carga. */
    size_t umbral = t->capacity - t->capacity / 4 -
                    (t->capacity % 4 != 0);
    if (t->size >= umbral) {
        if (tabla_redimensionar(t) != 0) {
            free(nueva->key);
            free(nueva->value);
            free(nueva);
            return -1;
        }
    }

    index = calcular_hash(clave) % t->capacity;
    nueva->next = t->buckets[index];
    t->buckets[index] = nueva;
    t->size++;
    return 0;
}

const char *tabla_obtener(const Tabla *t, const char *clave)
{
    if (!t || !clave || t->capacity == 0)
        return NULL;

    size_t index = calcular_hash(clave) % t->capacity;
    for (struct Entrada *actual = t->buckets[index]; actual; actual = actual->next) {
        if (strcmp(actual->key, clave) == 0)
            return actual->value;
    }
    return NULL;
}

int tabla_borrar(Tabla *t, const char *clave)
{
    if (!t || !clave || t->size == 0)
        return 0;

    size_t index = calcular_hash(clave) % t->capacity;
    struct Entrada *actual = t->buckets[index];
    struct Entrada *anterior = NULL;

    while (actual) {
        if (strcmp(actual->key, clave) == 0) {
            if (anterior)
                anterior->next = actual->next;
            else
                t->buckets[index] = actual->next;

            free(actual->key);
            free(actual->value);
            free(actual);
            t->size--;
            return 1;
        }
        anterior = actual;
        actual = actual->next;
    }
    return 0;
}

size_t tabla_tamano(const Tabla *t)
{
    return t ? t->size : 0;
}

void tabla_recorrer(const Tabla *t,
                    void (*f)(const char *, const char *, void *),
                    void *ctx)
{
    if (!t || !f)
        return;

    for (size_t i = 0; i < t->capacity; i++) {
        for (struct Entrada *actual = t->buckets[i]; actual; actual = actual->next)
            f(actual->key, actual->value, ctx);
    }
}
