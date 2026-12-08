/*
 * core/lu.c — LU-разложение плотной матрицы (метод Краута) и решение системы.
 *
 * Порт 1:1 из CirSim.java (CircuitJS1), функции lu_factor и lu_solve.
 * Алгоритм сохранён дословно, включая выбор ведущего элемента (pivoting)
 * и проверки на вырожденную матрицу, чтобы результаты совпадали с оригиналом.
 */
#include "sim.h"

/*
 * LU-разложение матрицы a[n][n] методом Краута с частичным выбором
 * ведущего элемента по столбцу. Результат записывается на место a.
 * ipvt[n] — массив перестановок строк.
 *
 * Возвращает 1 при успехе, 0 если матрица вырождена.
 */
int lu_factor(double **a, int n, int *ipvt)
{
    int i, j, k;

    /* Проверка на возможную вырожденность: строки целиком из нулей. */
    for (i = 0; i != n; i++) {
        int row_all_zeros = 1;
        for (j = 0; j != n; j++) {
            if (a[i][j] != 0) {
                row_all_zeros = 0;
                break;
            }
        }
        if (row_all_zeros)
            return 0;
    }

    /* Метод Краута; обход по столбцам. */
    for (j = 0; j != n; j++) {

        /* Верхнетреугольные элементы столбца. */
        for (i = 0; i != j; i++) {
            double q = a[i][j];
            for (k = 0; k != i; k++)
                q -= a[i][k] * a[k][j];
            a[i][j] = q;
        }

        /* Нижнетреугольные элементы столбца + поиск ведущего элемента. */
        double largest = 0;
        int largestRow = -1;
        for (i = j; i != n; i++) {
            double q = a[i][j];
            for (k = 0; k != j; k++)
                q -= a[i][k] * a[k][j];
            a[i][j] = q;
            double x = (q < 0) ? -q : q;   /* |q| */
            if (x >= largest) {
                largest = x;
                largestRow = i;
            }
        }

        /* Перестановка строк. */
        if (j != largestRow) {
            if (largestRow == -1)
                return 0;
            for (k = 0; k != n; k++) {
                double x = a[largestRow][k];
                a[largestRow][k] = a[j][k];
                a[j][k] = x;
            }
        }

        /* Запоминаем перестановку строк. */
        ipvt[j] = largestRow;

        /* Нуль на диагонали — вырожденная матрица. */
        if (a[j][j] == 0.0)
            return 0;

        if (j != n - 1) {
            double mult = 1.0 / a[j][j];
            for (i = j + 1; i != n; i++)
                a[i][j] *= mult;
        }
    }
    return 1;
}

/*
 * Решение системы n линейных уравнений по ранее выполненному LU-разложению.
 * На входе b[0..n-1] — правая часть; на выходе — решение.
 * Порт 1:1 из CirSim.java.
 */
void lu_solve(double **a, int n, int *ipvt, double *b)
{
    int i;

    /* Находим первый ненулевой элемент b. */
    for (i = 0; i != n; i++) {
        int row = ipvt[i];
        double swap = b[row];
        b[row] = b[i];
        b[i] = swap;
        if (swap != 0)
            break;
    }

    int bi = i++;
    for (; i < n; i++) {
        int row = ipvt[i];
        int j;
        double tot = b[row];
        b[row] = b[i];
        /* Прямая подстановка с использованием нижней треугольной матрицы. */
        for (j = bi; j < i; j++)
            tot -= a[i][j] * b[j];
        b[i] = tot;
    }
    for (i = n - 1; i >= 0; i--) {
        double tot = b[i];
        int j;
        /* Обратная подстановка с использованием верхней треугольной матрицы. */
        for (j = i + 1; j != n; j++)
            tot -= a[i][j] * b[j];
        b[i] = tot / a[i][i];
    }
}
