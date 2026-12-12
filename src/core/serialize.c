/*
 * core/serialize.c — текстовый формат схемы.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "serialize.h"
#include "elements/elements.h"

/* Вспомогательное: разбить строку на токены. */
static int tokenize(const char *line, char tokens[][32], int maxTok)
{
    int n = 0;
    const char *p = line;
    while (*p && n < maxTok) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            p++;
        if (!*p)
            break;
        int k = 0;
        while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && k < 31)
            tokens[n][k++] = *p++;
        tokens[n][k] = '\0';
        n++;
    }
    return n;
}

CircuitElm *elm_from_dump(const char *line)
{
    char tok[16][32];
    int n = tokenize(line, tok, 16);
    if (n < 6)
        return NULL;

    char type = tok[0][0];
    int x = atoi(tok[1]);
    int y = atoi(tok[2]);
    int x2 = atoi(tok[3]);
    int y2 = atoi(tok[4]);
    int flags = atoi(tok[5]);

    CircuitElm *e = NULL;
    switch (type) {
    case 'r':
        e = elm_create(ELM_RESISTOR, x, y, x2, y2);
        if (e && n >= 7) e->params[0] = atof(tok[6]);
        break;
    case 'w':
        e = elm_create(ELM_WIRE, x, y, x2, y2);
        break;
    case 'g':
        e = elm_create(ELM_GROUND, x, y, x2, y2);
        break;
    case 'v':
        e = elm_create(ELM_VOLTAGE_DC, x, y, x2, y2);
        if (e && n >= 8) {
            e->params[0] = atof(tok[6]);   /* waveform */
            e->params[1] = atof(tok[7]);   /* frequency */
            if (n >= 9)  e->params[2] = atof(tok[8]);   /* maxVoltage */
            if (n >= 10) e->params[3] = atof(tok[9]);   /* bias */
            if (n >= 11) e->params[4] = atof(tok[10]);  /* phase */
        }
        break;
    case 'c':
        e = elm_create(ELM_CAPACITOR, x, y, x2, y2);
        if (e && n >= 7) e->params[0] = atof(tok[6]);
        break;
    case 'l':
        e = elm_create(ELM_INDUCTOR, x, y, x2, y2);
        if (e && n >= 7) e->params[0] = atof(tok[6]);
        break;
    case 's':
        e = elm_create(ELM_SWITCH, x, y, x2, y2);
        if (e && n >= 7) e->flags = atoi(tok[6]);
        break;
    case 'd':
        e = elm_create(ELM_DIODE, x, y, x2, y2);
        break;
    case 't':
        e = elm_create(ELM_TRANSISTOR, x, y, x2, y2);
        if (e && n >= 7) e->flags = atoi(tok[6]);
        break;
    default:
        return NULL;
    }

    if (e) {
        e->flags = flags;
        /* Флаги могут влиять на геометрию символа (например, NPN/PNP у
         * транзистора) — пересчитываем точки после их установки. */
        if (e->setPoints)
            e->setPoints(e);
    }
    return e;
}

int sim_serialize(CircuitSim *sim, char *buf, size_t n)
{
    size_t used = 0;
    char line[256];

    used += (size_t)snprintf(buf + used, n - used, "# CircuitVisualizer v1\n");
    for (int i = 0; i < sim->elmCount && used < n; i++) {
        elm_dump(sim->elms[i], line, sizeof(line));
        used += (size_t)snprintf(buf + used, n - used, "%s\n", line);
    }
    return (int)used;
}

int sim_deserialize(CircuitSim *sim, const char *text)
{
    sim_clear(sim);

    const char *p = text;
    char line[256];
    while (*p) {
        /* Читаем строку. */
        int k = 0;
        while (*p && *p != '\n' && k < 255)
            line[k++] = *p++;
        line[k] = '\0';
        if (*p == '\n')
            p++;

        /* Пропускаем пустые строки и комментарии. */
        char *s = line;
        while (*s == ' ' || *s == '\t' || *s == '\r')
            s++;
        if (*s == '\0' || *s == '#')
            continue;

        CircuitElm *e = elm_from_dump(s);
        if (e)
            sim_add_elm(sim, e);
    }
    return 0;
}

int sim_clone(CircuitSim *src, CircuitSim *dst)
{
    char *buf = (char *)malloc((size_t)(src->elmCount + 1) * 256 + 64);
    if (!buf)
        return -1;
    sim_serialize(src, buf, (size_t)(src->elmCount + 1) * 256 + 64);
    int rc = sim_deserialize(dst, buf);
    free(buf);
    return rc;
}
