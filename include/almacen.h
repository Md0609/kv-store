#ifndef ALMACEN_H
#define ALMACEN_H
#include "tabla.h"

int almacen_guardar(const Tabla *t, const char *ruta);

int almacen_cargar(Tabla *t, const char *ruta);
#endif
