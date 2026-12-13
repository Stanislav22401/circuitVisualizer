/*
 * res/resource.h — идентификаторы ресурсов и команд меню.
 * Подключается и C-кодом (через app.h), и ресурсным компилятором (app.rc).
 */
#ifndef RESOURCE_H
#define RESOURCE_H

/* ------------------------------------------------------------------ */
/* Ресурсы                                                             */
/* ------------------------------------------------------------------ */

#define IDR_MAINMENU        100
#define IDR_MAINACCEL       101
#define IDI_APPICON         102
#define IDR_MAINTOOLBAR     103

/* ------------------------------------------------------------------ */
/* Команды меню                                                        */
/* ------------------------------------------------------------------ */

#define IDM_FILE_NEW        2001
#define IDM_FILE_OPEN       2002
#define IDM_FILE_SAVE       2003
#define IDM_FILE_SAVEAS     2004
#define IDM_FILE_EXIT       2005

#define IDM_EDIT_UNDO       2101
#define IDM_EDIT_REDO       2102
#define IDM_EDIT_CUT        2103
#define IDM_EDIT_COPY       2104
#define IDM_EDIT_PASTE      2105
#define IDM_EDIT_DELETE     2106
#define IDM_EDIT_SELECTALL  2107
#define IDM_EDIT_ROTATE     2108
#define IDM_EDIT_FLIP       2109
#define IDM_EDIT_PROPERTIES 2110

#define IDM_SIM_RUN         2201
#define IDM_SIM_RESET       2202
#define IDM_SIM_STEP        2203
#define IDM_SIM_SPEED       2204   /* диалог скорости (шагов на кадр) */

#define IDM_VIEW_GRID       2301
#define IDM_VIEW_VALUES     2302
#define IDM_VIEW_CURRENTS   2303
#define IDM_VIEW_ZOOMIN     2304
#define IDM_VIEW_ZOOMOUT    2305
#define IDM_VIEW_SCOPE      2306

#define IDM_SCOPE_ADDV      2310
#define IDM_SCOPE_ADDI      2311
#define IDM_SCOPE_CLEAR     2312
#define IDM_SCOPE_REMOVE    2313
#define IDM_SCOPE_WINLONG   2314
#define IDM_SCOPE_WINSHORT  2315

/* Меню «Рисовать»: команды добавления элементов (IDM_DRAW_BASE + индекс
 * в палитре). */
#define IDM_DRAW_BASE       2500
#define IDM_DRAW_SELECT     2599   /* вернуться в режим выделения */

#define IDM_HELP_ABOUT      2401
#define IDM_HELP_SHORTCUTS  2402

/* ------------------------------------------------------------------ */
/* Элементы управления                                                 */
/* ------------------------------------------------------------------ */

#define IDC_STATUS          1500
#define IDC_TOOLBAR         1501

/* Диалог ввода параметра. */
#define IDD_PARAM           200
#define IDC_PARAM_LABEL     1600
#define IDC_PARAM_EDIT      1601
#define IDC_PARAM_UNIT      1602
#define IDC_PARAM_OK        1603
#define IDC_PARAM_CANCEL    1604

/* Диалог скорости симуляции. */
#define IDD_SPEED           201
#define IDC_SPEED_EDIT      1610
#define IDC_SPEED_INFO      1611
#define IDC_SPEED_HINT      1612

#endif /* RESOURCE_H */
