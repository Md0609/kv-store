#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "comandos.h"

static int comparar_cadenas(const void *a, const void *b)
{
    const char *const *ka = a;
    const char *const *kb = b;
    return strcmp(*ka, *kb);
}

static int responder(char *out, size_t tam_out, const char *resp)
{
    if (!out || tam_out == 0)
        return -1;

    if (!resp)
        resp = "ERR memoria";

    size_t len = strlen(resp);
    if (len >= tam_out) {
        static const char error[] = "ERR respuesta demasiado larga";
        size_t n = sizeof(error) - 1;
        if (n >= tam_out)
            n = tam_out - 1;
        memcpy(out, error, n);
        out[n] = '\0';
        return -1;
    }

    memcpy(out, resp, len + 1);
    return 0;
}

struct claves_ctx {
    const char **claves;
    size_t capacidad;
    size_t cantidad;
};

static void recoger_clave(const char *clave, const char *valor, void *arg)
{
    (void)valor;
    struct claves_ctx *ctx = arg;
    if (ctx->cantidad < ctx->capacidad)
        ctx->claves[ctx->cantidad++] = clave;
}

int comando_ejecutar(Tabla *t, const char *linea, char *out, size_t tam_out)
{
    if (!out || tam_out == 0)
        return -1;
    out[0] = '\0';

    if (!t || !linea)
        return responder(out, tam_out, "ERR sintaxis");

    char *copia = strdup(linea);
    if (!copia)
        return responder(out, tam_out, "ERR memoria");

    size_t len = strlen(copia);
    while (len > 0 && (copia[len - 1] == '\n' || copia[len - 1] == '\r'))
        copia[--len] = '\0';

    char *p = copia;
    while (*p == ' ' || *p == '\t')
        p++;

    if (*p == '\0') {
        free(copia);
        responder(out, tam_out, "ERR sintaxis");
        return -1;
    }

    char *cmd = p;
    while (*p && *p != ' ' && *p != '\t')
        p++;
    if (*p)
        *p++ = '\0';
    while (*p == ' ' || *p == '\t')
        p++;

    if (strcmp(cmd, "QUIT") == 0) {
        int valido = (*p == '\0');
        free(copia);
        if (!valido) {
            responder(out, tam_out, "ERR sintaxis");
            return -1;
        }
        return 1;
    }

    if (strcmp(cmd, "SET") == 0) {
        char *clave = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        if (*p)
            *p++ = '\0';
        while (*p == ' ' || *p == '\t')
            p++;
        char *valor = p;

        if (*clave == '\0' || *valor == '\0' || strchr(valor, '\t')) {
            free(copia);
            responder(out, tam_out, "ERR sintaxis");
            return -1;
        }

        int resultado = tabla_poner(t, clave, valor);
        free(copia);
        if (resultado != 0) {
            responder(out, tam_out, "ERR memoria");
            return -1;
        }
        return responder(out, tam_out, "OK");
    }

    if (strcmp(cmd, "GET") == 0 || strcmp(cmd, "DEL") == 0) {
        char *clave = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        if (*p)
            *p++ = '\0';
        while (*p == ' ' || *p == '\t')
            p++;

        if (*clave == '\0' || *p != '\0') {
            free(copia);
            responder(out, tam_out, "ERR sintaxis");
            return -1;
        }

        if (strcmp(cmd, "GET") == 0) {
            const char *valor = tabla_obtener(t, clave);
            int resultado = responder(out, tam_out, valor ? valor : "(nil)");
            free(copia);
            return resultado;
        }

        int borrado = tabla_borrar(t, clave);
        free(copia);
        return responder(out, tam_out, borrado ? "1" : "0");
    }

    if (strcmp(cmd, "COUNT") == 0) {
        if (*p != '\0') {
            free(copia);
            responder(out, tam_out, "ERR sintaxis");
            return -1;
        }
        char buf[32];
        snprintf(buf, sizeof(buf), "%zu", tabla_tamano(t));
        free(copia);
        return responder(out, tam_out, buf);
    }

    if (strcmp(cmd, "KEYS") == 0) {
        if (*p != '\0') {
            free(copia);
            responder(out, tam_out, "ERR sintaxis");
            return -1;
        }

        size_t cantidad = tabla_tamano(t);
        if (cantidad == 0) {
            free(copia);
            return responder(out, tam_out, "(vacia)");
        }
        if (cantidad > SIZE_MAX / sizeof(char *)) {
            free(copia);
            responder(out, tam_out, "ERR memoria");
            return -1;
        }

        const char **claves = malloc(cantidad * sizeof(*claves));
        if (!claves) {
            free(copia);
            responder(out, tam_out, "ERR memoria");
            return -1;
        }

        struct claves_ctx ctx = {claves, cantidad, 0};
        tabla_recorrer(t, recoger_clave, &ctx);
        if (ctx.cantidad != cantidad) {
            free(claves);
            free(copia);
            responder(out, tam_out, "ERR memoria");
            return -1;
        }
        qsort(claves, cantidad, sizeof(*claves), comparar_cadenas);

        size_t total = 1;
        for (size_t i = 0; i < cantidad; i++) {
            size_t n = strlen(claves[i]);
            if (n > SIZE_MAX - total - (i != 0)) {
                free(claves);
                free(copia);
                responder(out, tam_out, "ERR memoria");
                return -1;
            }
            total += n + (i != 0);
        }

        char *resultado = malloc(total);
        if (!resultado) {
            free(claves);
            free(copia);
            responder(out, tam_out, "ERR memoria");
            return -1;
        }

        char *dest = resultado;
        for (size_t i = 0; i < cantidad; i++) {
            if (i)
                *dest++ = '\n';
            size_t n = strlen(claves[i]);
            memcpy(dest, claves[i], n);
            dest += n;
        }
        *dest = '\0';

        int r = responder(out, tam_out, resultado);
        free(resultado);
        free(claves);
        free(copia);
        return r;
    }

    free(copia);
    responder(out, tam_out, "ERR comando desconocido");
    return -1;
}
