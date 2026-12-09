#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "test.h"
#include "tabla.h"
#include "comandos.h"
#include "almacen.h"

static void contar(const char *k, const char *v, void *ctx)
{
    (void)k; (void)v;
    (*(int *)ctx)++;
}

static void test_tabla(void)
{
    Tabla *t = tabla_crear(2);              /* pequeña a propósito: obliga a hacer rehash */
    CHECK(t != NULL);
    CHECK(tabla_tamano(t) == 0);
    CHECK(tabla_obtener(t, "nada") == NULL);

    char clave[16], valor[16];
    for (int i = 0; i < 1000; i++) {
        snprintf(clave, sizeof clave, "k%d", i);
        snprintf(valor, sizeof valor, "v%d", i * 2);
        CHECK(tabla_poner(t, clave, valor) == 0);
    }
    CHECK(tabla_tamano(t) == 1000);
    CHECK_STR(tabla_obtener(t, "k0"), "v0");
    CHECK_STR(tabla_obtener(t, "k999"), "v1998");

    char buf[8] = "hola";                   /* ¿copia profunda de verdad? */
    CHECK(tabla_poner(t, "saludo", buf) == 0);
    strcpy(buf, "XXXX");
    CHECK_STR(tabla_obtener(t, "saludo"), "hola");

    CHECK(tabla_poner(t, "saludo", "adios") == 0);   /* sustituir, no duplicar */
    CHECK_STR(tabla_obtener(t, "saludo"), "adios");
    CHECK(tabla_tamano(t) == 1001);

    CHECK(tabla_borrar(t, "k500") == 1);
    CHECK(tabla_borrar(t, "k500") == 0);
    CHECK(tabla_obtener(t, "k500") == NULL);
    CHECK_STR(tabla_obtener(t, "k501"), "v1002");
    CHECK(tabla_tamano(t) == 1000);

    int n = 0;
    tabla_recorrer(t, contar, &n);
    CHECK(n == 1000);

    CHECK(tabla_poner(t, NULL, "x") == -1);
    CHECK(tabla_poner(t, "x", NULL) == -1);
    tabla_destruir(t);
    tabla_destruir(NULL);                   /* no debe petar */
}

static void test_comandos(void)
{
    Tabla *t = tabla_crear(0);
    char out[64];

    CHECK(comando_ejecutar(t, "SET nombre Mat\n", out, sizeof out) == 0);  CHECK_STR(out, "OK");
    CHECK(comando_ejecutar(t, "GET nombre", out, sizeof out) == 0);        CHECK_STR(out, "Mat");
    CHECK(comando_ejecutar(t, "SET  frase   hola que tal", out, sizeof out) == 0);
    CHECK(comando_ejecutar(t, "GET frase", out, sizeof out) == 0);         CHECK_STR(out, "hola que tal");
    CHECK(comando_ejecutar(t, "GET nadie", out, sizeof out) == 0);         CHECK_STR(out, "(nil)");
    CHECK(comando_ejecutar(t, "COUNT", out, sizeof out) == 0);             CHECK_STR(out, "2");
    CHECK(comando_ejecutar(t, "SET b 1", out, sizeof out) == 0);
    CHECK(comando_ejecutar(t, "KEYS", out, sizeof out) == 0);              CHECK_STR(out, "b\nfrase\nnombre");
    CHECK(comando_ejecutar(t, "DEL b", out, sizeof out) == 0);             CHECK_STR(out, "1");
    CHECK(comando_ejecutar(t, "DEL b", out, sizeof out) == 0);             CHECK_STR(out, "0");

    CHECK(comando_ejecutar(t, "SET solo_clave", out, sizeof out) == -1);   CHECK_STR(out, "ERR sintaxis");
    CHECK(comando_ejecutar(t, "GET", out, sizeof out) == -1);              CHECK_STR(out, "ERR sintaxis");
    CHECK(comando_ejecutar(t, "GET a b", out, sizeof out) == -1);          CHECK_STR(out, "ERR sintaxis");
    CHECK(comando_ejecutar(t, "SET k con\ttab", out, sizeof out) == -1);   CHECK_STR(out, "ERR sintaxis");
    CHECK(comando_ejecutar(t, "BAILA", out, sizeof out) == -1);            CHECK_STR(out, "ERR comando desconocido");
    CHECK(comando_ejecutar(t, "", out, sizeof out) == -1);                 CHECK_STR(out, "ERR sintaxis");
    CHECK(comando_ejecutar(t, "QUIT", out, sizeof out) == 1);              CHECK_STR(out, "");

    char mini[4];
    CHECK(comando_ejecutar(t, "GET frase", mini, sizeof mini) == -1);
    CHECK(strlen(mini) < sizeof mini);      /* nunca desborda: siempre termina en '\0' */

    comando_ejecutar(t, "KEYS", out, sizeof out);
    CHECK_STR(out, "frase\nnombre");
    tabla_destruir(t);

    Tabla *v = tabla_crear(0);
    CHECK(comando_ejecutar(v, "KEYS", out, sizeof out) == 0);              CHECK_STR(out, "(vacia)");
    tabla_destruir(v);
}

static void test_almacen(void)
{
    const char *ruta = "test_c10.db";
    unlink(ruta);

    Tabla *t = tabla_crear(0);
    CHECK(almacen_cargar(t, ruta) == 0);     /* no existe: base de datos vacía */
    char clave[16], valor[64];
    for (int i = 0; i < 300; i++) {          /* bastantes datos para que read llegue en trozos */
        snprintf(clave, sizeof clave, "clave%d", i);
        snprintf(valor, sizeof valor, "valor numero %d con espacios", i);
        tabla_poner(t, clave, valor);
    }
    CHECK(almacen_guardar(t, ruta) == 0);
    CHECK(access("test_c10.db.tmp", F_OK) != 0);   /* el .tmp ya se renombró */
    tabla_destruir(t);

    Tabla *u = tabla_crear(0);
    CHECK(almacen_cargar(u, ruta) == 300);
    CHECK(tabla_tamano(u) == 300);
    CHECK_STR(tabla_obtener(u, "clave0"), "valor numero 0 con espacios");
    CHECK_STR(tabla_obtener(u, "clave299"), "valor numero 299 con espacios");
    tabla_destruir(u);

    CHECK(almacen_guardar(NULL, ruta) == -1);
    unlink(ruta);
}

int main(void)
{
    test_tabla();
    test_comandos();
    test_almacen();
    return TEST_RESUMEN();
}
