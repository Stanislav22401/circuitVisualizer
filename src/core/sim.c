/*
 * core/sim.c — численное ядро: анализ схемы, сборка матрицы, решение.
 *
 * Порт основных частей CirSim.java (CircuitJS1): analyzeCircuit,
 * stampCircuit, runCircuit и вспомогательные штампы.
 *
 * Сознательные упрощения MVP (не влияют на результаты расчёта):
 *   - Матрица не упрощается (simplifyMatrix опущен) — решается целиком.
 *   - Провод — обычный резистор с малым сопротивлением, поэтому отдельный
 *     механизм wireInfoList/calcWireInfo не нужен.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "sim.h"

/* Сопротивление, которым «плавающие» узлы подключаются к земле. */
#define BIG_RESISTANCE 1e8

static void calc_wire_currents(CircuitSim *sim);

/* ------------------------------------------------------------------ */
/* Жизненный цикл                                                      */
/* ------------------------------------------------------------------ */

CircuitSim *sim_create(void)
{
    CircuitSim *sim = (CircuitSim *)calloc(1, sizeof(CircuitSim));
    if (!sim)
        return NULL;

    sim->elmCap = 16;
    sim->elms = (CircuitElm **)calloc((size_t)sim->elmCap, sizeof(CircuitElm *));
    if (!sim->elms) {
        free(sim);
        return NULL;
    }

    sim->maxTimeStep = 5e-6;
    sim->minTimeStep = 1e-9;
    sim->timeStep = sim->maxTimeStep;
    sim->t = 0.0;
    return sim;
}

static void free_matrix(double **m, int n)
{
    if (!m)
        return;
    for (int i = 0; i < n; i++)
        free(m[i]);
    free(m);
}

static double **alloc_matrix(int n)
{
    if (n <= 0)
        return NULL;
    double **m = (double **)calloc((size_t)n, sizeof(double *));
    if (!m)
        return NULL;
    for (int i = 0; i < n; i++) {
        m[i] = (double *)calloc((size_t)n, sizeof(double));
        if (!m[i]) {
            free_matrix(m, i);
            return NULL;
        }
    }
    return m;
}

void sim_destroy(CircuitSim *sim)
{
    if (!sim)
        return;
    sim_clear(sim);
    free(sim->elms);
    free(sim->nodes);
    free_matrix(sim->matrix, sim->matrixSize);
    free_matrix(sim->origMatrix, sim->matrixSize);
    free(sim->rightSide);
    free(sim->origRightSide);
    free(sim->permute);
    free(sim->nodeVoltages);
    free(sim->lastNodeVoltages);
    free(sim->voltageSources);
    free(sim);
}

void sim_add_elm(CircuitSim *sim, CircuitElm *e)
{
    if (sim->elmCount >= sim->elmCap) {
        sim->elmCap *= 2;
        sim->elms = (CircuitElm **)realloc(sim->elms,
                                           (size_t)sim->elmCap * sizeof(CircuitElm *));
    }
    sim->elms[sim->elmCount++] = e;
}

void sim_remove_elm(CircuitSim *sim, int index)
{
    if (index < 0 || index >= sim->elmCount)
        return;
    CircuitElm *e = sim->elms[index];
    /* Уведомляем слушателей до освобождения памяти. */
    for (int i = 0; i < sim->listenerCount; i++)
        if (sim->listeners[i].cb)
            sim->listeners[i].cb(sim->listeners[i].user, e);
    if (e)
        elm_destroy(e);
    /* Сдвигаем остаток массива. */
    for (int i = index; i < sim->elmCount - 1; i++)
        sim->elms[i] = sim->elms[i + 1];
    sim->elmCount--;
}

void sim_add_elm_listener(CircuitSim *sim,
                          void (*cb)(void *user, CircuitElm *e),
                          void *user)
{
    if (sim->listenerCount >= 4)
        return;
    sim->listeners[sim->listenerCount].cb = cb;
    sim->listeners[sim->listenerCount].user = user;
    sim->listenerCount++;
}

void sim_remove_elm_listener(CircuitSim *sim,
                             void (*cb)(void *user, CircuitElm *e),
                             void *user)
{
    for (int i = 0; i < sim->listenerCount; i++) {
        if (sim->listeners[i].cb == cb && sim->listeners[i].user == user) {
            for (int k = i; k < sim->listenerCount - 1; k++)
                sim->listeners[k] = sim->listeners[k + 1];
            sim->listenerCount--;
            return;
        }
    }
}

void sim_remove_elm_ptr(CircuitSim *sim, CircuitElm *e)
{
    for (int i = 0; i < sim->elmCount; i++) {
        if (sim->elms[i] == e) {
            sim_remove_elm(sim, i);
            return;
        }
    }
}

int sim_find_elm_at(CircuitSim *sim, int x, int y)
{
    /* Ищем сверху вниз (последний добавленный — верхний). */
    for (int i = sim->elmCount - 1; i >= 0; i--) {
        CircuitElm *e = sim->elms[i];
        if (elm_contains(e, x, y))
            return i;
    }
    return -1;
}

void sim_clear(CircuitSim *sim)
{
    for (int i = 0; i < sim->elmCount; i++) {
        CircuitElm *e = sim->elms[i];
        /* Уведомляем слушателей до освобождения памяти. */
        for (int k = 0; k < sim->listenerCount; k++)
            if (sim->listeners[k].cb)
                sim->listeners[k].cb(sim->listeners[k].user, e);
        if (e && e->destroy)
            e->destroy(e);
    }
    sim->elmCount = 0;
    for (int i = 0; i < sim->nodeCount; i++)
        free(sim->nodes[i].links);
    sim->nodeCount = 0;

    free_matrix(sim->matrix, sim->matrixSize);
    free_matrix(sim->origMatrix, sim->matrixSize);
    sim->matrix = NULL;
    sim->origMatrix = NULL;
    sim->matrixSize = 0;

    free(sim->rightSide);      sim->rightSide = NULL;
    free(sim->origRightSide);  sim->origRightSide = NULL;
    free(sim->permute);        sim->permute = NULL;
    free(sim->nodeVoltages);   sim->nodeVoltages = NULL;
    free(sim->lastNodeVoltages); sim->lastNodeVoltages = NULL;
    free(sim->voltageSources); sim->voltageSources = NULL;
    sim->voltageSourceCount = 0;
}

/* ------------------------------------------------------------------ */
/* Работа с узлами                                                     */
/* ------------------------------------------------------------------ */

static CircuitNode *get_node(CircuitSim *sim, int idx)
{
    if (idx < 0 || idx >= sim->nodeCount)
        return NULL;
    return &sim->nodes[idx];
}

static void node_add_link(CircuitSim *sim, int node, CircuitElm *elm, int num)
{
    CircuitNode *cn = get_node(sim, node);
    if (!cn)
        return;
    if (cn->linksCount >= cn->linksCap) {
        cn->linksCap = cn->linksCap ? cn->linksCap * 2 : 4;
        cn->links = (CircuitNodeLink *)realloc(cn->links,
                                               (size_t)cn->linksCap * sizeof(CircuitNodeLink));
    }
    cn->links[cn->linksCount].elm = elm;
    cn->links[cn->linksCount].num = num;
    cn->linksCount++;
}

/* Число выводов элемента (через vtable либо 2 по умолчанию). */
static int ce_post_count(CircuitElm *e)
{
    if (e->getPostCount)
        return e->getPostCount(e);
    return 2;
}

/* Выделить новый узел, вернуть его индекс. */
static int alloc_node(CircuitSim *sim, int internal)
{
    if (sim->nodeCount >= sim->nodeCap) {
        sim->nodeCap = sim->nodeCap ? sim->nodeCap * 2 : 16;
        sim->nodes = (CircuitNode *)realloc(sim->nodes,
                                            (size_t)sim->nodeCap * sizeof(CircuitNode));
    }
    CircuitNode *cn = &sim->nodes[sim->nodeCount];
    memset(cn, 0, sizeof(*cn));
    cn->internal = internal;
    return sim->nodeCount++;
}

/* ------------------------------------------------------------------ */
/* Анализ схемы                                                        */
/* ------------------------------------------------------------------ */

/* Union-find для объединения выводов, соединённых проводами. */
static int uf_find(int *parent, int x)
{
    while (parent[x] != x) {
        parent[x] = parent[parent[x]];
        x = parent[x];
    }
    return x;
}

static void uf_union(int *parent, int a, int b)
{
    int ra = uf_find(parent, a);
    int rb = uf_find(parent, b);
    if (ra != rb)
        parent[ra] = rb;
}

int analyze_circuit(CircuitSim *sim)
{
    int i, j;

    /* Сброс прежнего состояния узлов. */
    for (i = 0; i < sim->nodeCount; i++)
        free(sim->nodes[i].links);
    sim->nodeCount = 0;
    sim->stopFlag = 0;
    sim->stopMessage = NULL;

    if (sim->elmCount == 0)
        return 0;

    /* Собираем все выводы в плоский список «слотов». */
    int totalPosts = 0;
    for (i = 0; i < sim->elmCount; i++)
        totalPosts += ce_post_count(sim->elms[i]);

    int *parent = (int *)malloc((size_t)totalPosts * sizeof(int));
    int *px = (int *)malloc((size_t)totalPosts * sizeof(int));
    int *py = (int *)malloc((size_t)totalPosts * sizeof(int));
    int *ownerElm = (int *)malloc((size_t)totalPosts * sizeof(int));
    int *ownerNum = (int *)malloc((size_t)totalPosts * sizeof(int));

    int slot = 0;
    for (i = 0; i < sim->elmCount; i++) {
        CircuitElm *ce = sim->elms[i];
        int pc = ce_post_count(ce);
        for (j = 0; j < pc; j++) {
            Point p = elm_get_post(ce, j);
            parent[slot] = slot;
            px[slot] = p.x;
            py[slot] = p.y;
            ownerElm[slot] = i;
            ownerNum[slot] = j;
            slot++;
        }
    }

    /* Объединяем совпадающие по координатам выводы. */
    for (i = 0; i < totalPosts; i++) {
        for (j = i + 1; j < totalPosts; j++) {
            if (px[i] == px[j] && py[i] == py[j])
                uf_union(parent, i, j);
        }
    }

    /* Провода объединяют свои концы в один узел. */
    for (i = 0; i < sim->elmCount; i++) {
        if (sim->elms[i]->type != ELM_WIRE)
            continue;
        /* Находим слоты первого и второго вывода провода. */
        int s0 = -1, s1 = -1;
        for (j = 0; j < totalPosts; j++) {
            if (ownerElm[j] == i) {
                if (ownerNum[j] == 0) s0 = j;
                else if (ownerNum[j] == 1) s1 = j;
            }
        }
        if (s0 >= 0 && s1 >= 0)
            uf_union(parent, s0, s1);
    }

    /* Узел 0 — земля. */
    alloc_node(sim, 0);

    /* Корни -> номера узлов. */
    int *rootNode = (int *)malloc((size_t)totalPosts * sizeof(int));
    for (i = 0; i < totalPosts; i++)
        rootNode[i] = -1;

    /* Земля: корень вывода земли получает номер 0. */
    int gotGround = 0;
    for (i = 0; i < sim->elmCount; i++) {
        if (sim->elms[i]->type != ELM_GROUND)
            continue;
        gotGround = 1;
        for (j = 0; j < totalPosts; j++) {
            if (ownerElm[j] == i)
                rootNode[uf_find(parent, j)] = 0;
        }
    }

    /* Если земли нет — первую точку первого источника напряжения делаем
     * землёй (как setGroundNode в оригинале). */
    if (!gotGround) {
        for (i = 0; i < sim->elmCount && !gotGround; i++) {
            CircuitElm *ce = sim->elms[i];
            int ivs = ce->getVoltageSourceCount ? ce->getVoltageSourceCount(ce) : 0;
            if (ivs <= 0)
                continue;
            for (j = 0; j < totalPosts; j++) {
                if (ownerElm[j] == i && ownerNum[j] == 0) {
                    rootNode[uf_find(parent, j)] = 0;
                    gotGround = 1;
                    break;
                }
            }
        }
    }

    /* Остальным корням — новые номера узлов. */
    for (i = 0; i < totalPosts; i++) {
        int r = uf_find(parent, i);
        if (rootNode[r] == -1)
            rootNode[r] = alloc_node(sim, 0);
    }

    /* Назначаем узлы выводам и строим связи. */
    for (i = 0; i < totalPosts; i++) {
        CircuitElm *ce = sim->elms[ownerElm[i]];
        int node = rootNode[uf_find(parent, i)];
        ce->nodes[ownerNum[i]] = node;
        node_add_link(sim, node, ce, ownerNum[i]);
    }

    /* Внутренние узлы компонентов (напр. диод с последовательным
     * сопротивлением, транзистор). Нумеруются после выводов. */
    for (i = 0; i < sim->elmCount; i++) {
        CircuitElm *ce = sim->elms[i];
        int inodes = ce->getInternalNodeCount ? ce->getInternalNodeCount(ce) : 0;
        int pc = ce_post_count(ce);
        for (j = 0; j < inodes; j++) {
            int node = alloc_node(sim, 1);
            ce->nodes[pc + j] = node;
            node_add_link(sim, node, ce, pc + j);
        }
    }

    free(parent);
    free(px);
    free(py);
    free(ownerElm);
    free(ownerNum);
    free(rootNode);

    /* Подсчёт источников напряжения и определение нелинейности. */
    sim->circuitNonLinear = 0;
    int vscount = 0;
    for (i = 0; i < sim->elmCount; i++) {
        CircuitElm *ce = sim->elms[i];
        if (ce->nonLinear && ce->nonLinear(ce))
            sim->circuitNonLinear = 1;
        int ivs = ce->getVoltageSourceCount ? ce->getVoltageSourceCount(ce) : 0;
        vscount += ivs;
    }
    sim->voltageSourceCount = vscount;

    free(sim->voltageSources);
    sim->voltageSources = vscount
        ? (CircuitElm **)calloc((size_t)vscount, sizeof(CircuitElm *))
        : NULL;

    /* Назначаем индексы источников напряжения. */
    int vn = 0;
    for (i = 0; i < sim->elmCount; i++) {
        CircuitElm *ce = sim->elms[i];
        int ivs = ce->getVoltageSourceCount ? ce->getVoltageSourceCount(ce) : 0;
        for (j = 0; j < ivs; j++) {
            sim->voltageSources[vn] = ce;
            if (ce->setVoltageSource)
                ce->setVoltageSource(ce, j, vn);
            vn++;
        }
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* Штампы матрицы                                                      */
/* ------------------------------------------------------------------ */

void stamp_matrix(CircuitSim *sim, int i, int j, double x)
{
    if (i > 0 && j > 0)
        sim->matrix[i - 1][j - 1] += x;
}

void stamp_right_side(CircuitSim *sim, int i, double x)
{
    if (i > 0)
        sim->rightSide[i - 1] += x;
}

void stamp_non_linear(CircuitSim *sim, int i)
{
    (void)sim;
    (void)i;
    /* В MVP матрица не упрощается, поэтому отдельная пометка нелинейных
     * строк не требуется: для нелинейной схемы матрица целиком
     * пересобирается и разлагается на каждой итерации. */
}

void stamp_resistor(CircuitSim *sim, int n1, int n2, double r)
{
    double r0 = 1.0 / r;
    stamp_matrix(sim, n1, n1, r0);
    stamp_matrix(sim, n2, n2, r0);
    stamp_matrix(sim, n1, n2, -r0);
    stamp_matrix(sim, n2, n1, -r0);
}

void stamp_conductance(CircuitSim *sim, int n1, int n2, double r0)
{
    stamp_matrix(sim, n1, n1, r0);
    stamp_matrix(sim, n2, n2, r0);
    stamp_matrix(sim, n1, n2, -r0);
    stamp_matrix(sim, n2, n1, -r0);
}

void stamp_voltage_source(CircuitSim *sim, int n1, int n2, int vs, double v)
{
    int vn = sim->nodeCount + vs;
    stamp_matrix(sim, vn, n1, -1);
    stamp_matrix(sim, vn, n2, 1);
    stamp_right_side(sim, vn, v);
    stamp_matrix(sim, n1, vn, 1);
    stamp_matrix(sim, n2, vn, -1);
}

void stamp_voltage_source_noval(CircuitSim *sim, int n1, int n2, int vs)
{
    int vn = sim->nodeCount + vs;
    stamp_matrix(sim, vn, n1, -1);
    stamp_matrix(sim, vn, n2, 1);
    stamp_matrix(sim, n1, vn, 1);
    stamp_matrix(sim, n2, vn, -1);
}

void update_voltage_source(CircuitSim *sim, int vs, double v)
{
    stamp_right_side(sim, sim->nodeCount + vs, v);
}

void stamp_current_source(CircuitSim *sim, int n1, int n2, double i)
{
    stamp_right_side(sim, n1, -i);
    stamp_right_side(sim, n2, i);
}

void stamp_vcvs(CircuitSim *sim, int n1, int n2, double coef, int vs)
{
    int vn = sim->nodeCount + vs;
    stamp_matrix(sim, vn, n1, coef);
    stamp_matrix(sim, vn, n2, -coef);
}

void stamp_vccs(CircuitSim *sim, int cn1, int cn2, int vn1, int vn2, double g)
{
    stamp_matrix(sim, cn1, vn1, g);
    stamp_matrix(sim, cn2, vn2, g);
    stamp_matrix(sim, cn1, vn2, -g);
    stamp_matrix(sim, cn2, vn1, -g);
}

void stamp_cccs(CircuitSim *sim, int n1, int n2, int vs, double gain)
{
    int vn = sim->nodeCount + vs;
    stamp_matrix(sim, n1, vn, gain);
    stamp_matrix(sim, n2, vn, -gain);
}

/* ------------------------------------------------------------------ */
/* Сборка матрицы                                                      */
/* ------------------------------------------------------------------ */

/* Пересоздать «плавающие» узлы как заземлённые резистором. */
static void connect_unconnected(CircuitSim *sim)
{
    /* Определяем достижимость от земли. */
    int n = sim->nodeCount;
    unsigned char *reach = (unsigned char *)calloc((size_t)n, 1);
    reach[0] = 1;
    int changed = 1;
    while (changed) {
        changed = 0;
        for (int i = 0; i < sim->elmCount; i++) {
            CircuitElm *ce = sim->elms[i];
            int pc = ce_post_count(ce);
            int any = 0;
            for (int j = 0; j < pc; j++)
                if (ce->nodes[j] >= 0 && reach[ce->nodes[j]])
                    any = 1;
            if (!any)
                continue;
            for (int j = 0; j < pc; j++) {
                int nn = ce->nodes[j];
                if (nn >= 0 && !reach[nn]) {
                    reach[nn] = 1;
                    changed = 1;
                }
            }
        }
    }
    for (int i = 1; i < n; i++) {
        if (!reach[i])
            stamp_resistor(sim, 0, i, BIG_RESISTANCE);
    }
    free(reach);
}

int stamp_circuit(CircuitSim *sim)
{
    int i;

    if (sim->elmCount == 0)
        return 0;

    int matrixSize = (sim->nodeCount - 1) + sim->voltageSourceCount;
    if (matrixSize < 0)
        matrixSize = 0;

    /* Освобождаем предыдущие матрицы. */
    free_matrix(sim->matrix, sim->matrixSize);
    free_matrix(sim->origMatrix, sim->matrixSize);
    free(sim->rightSide);
    free(sim->origRightSide);
    free(sim->permute);
    free(sim->nodeVoltages);
    free(sim->lastNodeVoltages);

    sim->matrixSize = matrixSize;
    sim->matrix = alloc_matrix(matrixSize);
    sim->origMatrix = alloc_matrix(matrixSize);
    sim->rightSide = (double *)calloc((size_t)(matrixSize ? matrixSize : 1), sizeof(double));
    sim->origRightSide = (double *)calloc((size_t)(matrixSize ? matrixSize : 1), sizeof(double));
    sim->permute = (int *)calloc((size_t)(matrixSize ? matrixSize : 1), sizeof(int));
    sim->nodeVoltages = (double *)calloc((size_t)(sim->nodeCount ? sim->nodeCount : 1), sizeof(double));
    sim->lastNodeVoltages = (double *)calloc((size_t)(sim->nodeCount ? sim->nodeCount : 1), sizeof(double));

    connect_unconnected(sim);

    /* Собираем линейные элементы. */
    for (i = 0; i < sim->elmCount; i++) {
        CircuitElm *ce = sim->elms[i];
        if (ce->stamp)
            ce->stamp(ce, sim);
    }

    /* Сохраняем исходную матрицу и правую часть. */
    for (i = 0; i < matrixSize; i++) {
        memcpy(sim->origMatrix[i], sim->matrix[i], (size_t)matrixSize * sizeof(double));
        sim->origRightSide[i] = sim->rightSide[i];
    }

    /* Для линейной схемы LU-разложение делаем один раз. */
    if (!sim->circuitNonLinear) {
        if (!lu_factor(sim->matrix, sim->matrixSize, sim->permute)) {
            sim->stopFlag = 1;
            sim->stopMessage = "Singular matrix!";
            return -1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Применение решения                                                  */
/* ------------------------------------------------------------------ */

static void set_node_voltages(CircuitSim *sim, double *nv)
{
    for (int j = 0; j < sim->nodeCount - 1; j++) {
        double res = nv[j];
        CircuitNode *cn = get_node(sim, j + 1);
        if (!cn)
            continue;
        for (int k = 0; k < cn->linksCount; k++) {
            CircuitNodeLink *cnl = &cn->links[k];
            if (cnl->elm->setNodeVoltage)
                cnl->elm->setNodeVoltage(cnl->elm, cnl->num, res);
        }
    }
}

static void apply_solved_right_side(CircuitSim *sim, double *rs)
{
    int j;
    for (j = 0; j < sim->matrixSize; j++) {
        double res = rs[j];
        if (j < sim->nodeCount - 1) {
            sim->nodeVoltages[j] = res;
        } else {
            int ji = j - (sim->nodeCount - 1);
            if (ji < sim->voltageSourceCount && sim->voltageSources[ji]) {
                CircuitElm *vs = sim->voltageSources[ji];
                if (vs->setCurrent)
                    vs->setCurrent(vs, ji, res);
                else
                    vs->current = res;
            }
        }
    }
    set_node_voltages(sim, sim->nodeVoltages);
}

/* ------------------------------------------------------------------ */
/* Итерационный цикл                                                   */
/* ------------------------------------------------------------------ */

int run_circuit(CircuitSim *sim)
{
    int i;

    if (sim->matrixSize <= 0 || sim->elmCount == 0)
        return 0;

    int subiterCount = (sim->adjustTimeStep && sim->timeStep / 2 > sim->minTimeStep)
                       ? 100 : 5000;
    int subiter;

    /* startIteration вызывается один раз на шаг времени, до итераций Ньютона
     * (реактивные элементы вычисляют здесь источник компаньон-модели). */
    for (i = 0; i < sim->elmCount; i++) {
        CircuitElm *ce = sim->elms[i];
        if (ce->startIteration)
            ce->startIteration(ce, sim);
    }

    for (subiter = 0; subiter < subiterCount; subiter++) {
        sim->converged = 1;
        sim->subIterations = subiter;

        /* Восстанавливаем правую часть; для нелинейной схемы — и матрицу. */
        memcpy(sim->rightSide, sim->origRightSide,
               (size_t)sim->matrixSize * sizeof(double));
        if (sim->circuitNonLinear) {
            for (i = 0; i < sim->matrixSize; i++)
                memcpy(sim->matrix[i], sim->origMatrix[i],
                       (size_t)sim->matrixSize * sizeof(double));
        }

        for (i = 0; i < sim->elmCount; i++) {
            CircuitElm *ce = sim->elms[i];
            if (ce->doStep)
                ce->doStep(ce, sim);
        }

        if (sim->stopFlag)
            return -1;

        if (sim->circuitNonLinear) {
            if (sim->converged && subiter > 0)
                break;
            if (!lu_factor(sim->matrix, sim->matrixSize, sim->permute)) {
                sim->stopFlag = 1;
                sim->stopMessage = "Singular matrix!";
                return -1;
            }
        }

        lu_solve(sim->matrix, sim->matrixSize, sim->permute, sim->rightSide);
        apply_solved_right_side(sim, sim->rightSide);

        if (!sim->circuitNonLinear)
            break;
    }

    if (subiter == subiterCount) {
        /* Не сошлось: при адаптивном шаге уменьшаем его и повторяем. */
        if (sim->adjustTimeStep && sim->timeStep / 2 > sim->minTimeStep) {
            sim->timeStep /= 2;
            return run_circuit(sim);
        }
        sim->stopFlag = 1;
        sim->stopMessage = "Convergence failed!";
        return -1;
    }

    sim->t += sim->timeStep;

    /* Запоминаем напряжения узлов для возможного перезапуска. */
    for (i = 0; i < sim->nodeCount; i++)
        sim->lastNodeVoltages[i] = sim->nodeVoltages[i];

    /* stepFinished вызывается после сходимости: реактивные элементы
     * фиксируют состояние (напр. напряжение на конденсаторе). */
    for (i = 0; i < sim->elmCount; i++) {
        CircuitElm *ce = sim->elms[i];
        if (ce->stepFinished)
            ce->stepFinished(ce, sim);
    }

    /* Пересчёт токов элементов. */
    for (i = 0; i < sim->elmCount; i++) {
        CircuitElm *ce = sim->elms[i];
        if (ce->calculateCurrent)
            ce->calculateCurrent(ce);
    }

    /* Токи проводов вычисляются отдельно: у них напряжение на концах
     * одинаково, поэтому ток берётся как сумма токов соседей. */
    calc_wire_currents(sim);

    return 0;
}

/* Пересчёт токов проводов.
 *
 * Провод объединяет свои концы в один узел (union-find), поэтому его ток
 * нельзя получить из разности потенциалов (напряжения на концах равны).
 * Как и в circuitjs1 (calcWireCurrents), ток провода равен сумме токов
 * соседних элементов, подключённых к одному из его концов.
 *
 * Концы провода обрабатываются в порядке зависимостей: конец «готов»,
 * когда все его соседи (кроме самого провода) — не непросчитанные провода.
 * Проходим список несколько раз, пока не разрешим все провода. */
static void calc_wire_currents(CircuitSim *sim)
{
    int n = sim->elmCount;
    if (n <= 0)
        return;
    int *done = (int *)calloc((size_t)n, sizeof(int));
    if (!done)
        return;

    int remaining = 0;
    for (int i = 0; i < n; i++)
        if (sim->elms[i]->type == ELM_WIRE)
            remaining++;

    int progress = 1;
    while (remaining > 0 && progress) {
        progress = 0;
        for (int i = 0; i < n; i++) {
            CircuitElm *w = sim->elms[i];
            if (w->type != ELM_WIRE || done[i])
                continue;

            int resolved = 0;
            for (int post = 0; post < 2 && !resolved; post++) {
                Point p = elm_get_post(w, post);
                double cur = 0;
                int ready = 1, found = 0;
                for (int k = 0; k < n; k++) {
                    CircuitElm *ce = sim->elms[k];
                    if (ce == w)
                        continue;
                    int pc = ce->getPostCount ? ce->getPostCount(ce) : 2;
                    for (int q = 0; q < pc; q++) {
                        Point cp = elm_get_post(ce, q);
                        if (cp.x != p.x || cp.y != p.y)
                            continue;
                        found = 1;
                        if (ce->type == ELM_WIRE) {
                            /* Сосед-провод: используем его ток, только если
                             * он уже посчитан, иначе конец не готов. */
                            if (!done[k])
                                ready = 0;
                        }
                        cur += elm_get_current_into_node(ce, q);
                    }
                }
                if (found && ready) {
                    w->current = (post == 0) ? cur : -cur;
                    done[i] = 1;
                    remaining--;
                    progress = 1;
                    resolved = 1;
                }
            }
        }
    }

    free(done);
}

/* ------------------------------------------------------------------ */
/* Доступ к результатам                                                */
/* ------------------------------------------------------------------ */

double sim_node_voltage(CircuitSim *sim, int node)
{
    if (node == 0)
        return 0.0;
    if (node < 0 || node > sim->nodeCount - 1)
        return 0.0;
    return sim->nodeVoltages[node - 1];
}
