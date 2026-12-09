#ifndef COMANDOS_H
#define COMANDOS_H
#include <stddef.h>
#include "tabla.h"

int comando_ejecutar(Tabla *t, const char *linea, char *out, size_t tam_out);
#endif
