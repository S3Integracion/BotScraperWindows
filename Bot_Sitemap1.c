// Bibliotecas utilizadas
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <tlhelp32.h>

// Variables de inicializacion de Chrome
#define CHROME_PATH "C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe"
#define URL "https://amazon.com"

// Posición y tamaño de ventana
#define WIN_X 0
#define WIN_Y 0
#define WIN_WIDTH 1240
#define WIN_HEIGHT 720

// Coordenadas del botón "Start Scraping" dentro de la ventana Chrome
#define SCRAPE_BTN_X 980
#define SCRAPE_BTN_Y 160

// Sitemap al que apunta este bot (fila 1 de la lista de Web Scraper)
#define SITEMAP_NUMBER 1
#define SITEMAP_X 300
#define SITEMAP_Y 186

// Tiempos de espera en milisegundos
#define WAIT_TIME 10000
#define CLICK_DURATION 1000
#define KEY_DURATION 1000

// Número máximo de intentos para cada acción
#define MAX_RETRIES 3

// Nombre del archivo de log
#define LOG_FILENAME "log.txt"

// Archivo de log global
FILE* g_log_file = NULL;

// Estructura para almacenar información de ventana
typedef struct {
    char className[256];
    char title[256];
    HWND hwnd;
} WindowInfo;

// Función para obtener la ruta del ejecutable
void get_executable_path(char* buffer, int buffer_size) {
    GetModuleFileName(NULL, buffer, buffer_size);
    
    // Encontrar la última barra para obtener solo el directorio
    char* last_slash = strrchr(buffer, '\\');
    if (last_slash != NULL) {
        *(last_slash + 1) = '\0'; // Truncar después de la última barra
    }
}

// Función para inicializar el archivo de log
void init_log() {
    char executable_path[MAX_PATH];
    char log_path[MAX_PATH];
    
    get_executable_path(executable_path, MAX_PATH);
    sprintf(log_path, "%s%s", executable_path, LOG_FILENAME);
    
    // Abrir el archivo en modo escritura (sobrescribir si existe)
    g_log_file = fopen(log_path, "w");
    if (g_log_file == NULL) {
        // Si no se puede abrir el archivo, intentamos en el directorio actual
        g_log_file = fopen(LOG_FILENAME, "w");
    }
    
    // Si aún no se puede crear, no hay mucho que podamos hacer
    if (g_log_file == NULL) {
        return;
    }
    
    // Escribir encabezado con fecha y hora
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    
    char timestamp[26];
    strftime(timestamp, 26, "%Y-%m-%d %H:%M:%S", tm_info);
    
    fprintf(g_log_file, "=== AutoScrap1 Log iniciado: %s ===\n\n", timestamp);
    fflush(g_log_file);
}

// Función para escribir en el log
void log_message(const char* format, ...) {
    if (g_log_file == NULL) return;
    
    // Obtener timestamp
    time_t now = time(NULL);
    struct tm* tm_info = localtime(&now);
    
    char timestamp[26];
    strftime(timestamp, 26, "%Y-%m-%d %H:%M:%S", tm_info);
    
    // Escribir timestamp
    fprintf(g_log_file, "[%s] ", timestamp);
    
    // Escribir mensaje con argumentos variables
    va_list args;
    va_start(args, format);
    vfprintf(g_log_file, format, args);
    va_end(args);
    
    // Asegurar que se escriba al archivo inmediatamente
    fprintf(g_log_file, "\n");
    fflush(g_log_file);
}

// Función para cerrar el log
void close_log() {
    if (g_log_file != NULL) {
        time_t now = time(NULL);
        struct tm* tm_info = localtime(&now);
        
        char timestamp[26];
        strftime(timestamp, 26, "%Y-%m-%d %H:%M:%S", tm_info);
        
        fprintf(g_log_file, "\n=== AutoScrap1 Log finalizado: %s ===\n", timestamp);
        fclose(g_log_file);
        g_log_file = NULL;
    }
}

// Devuelve TRUE si la ventana pertenece al proceso chrome.exe.
// Otras apps (Claude, VS Code, Copilot...) también usan la clase Chrome_WidgetWin_1
// y no deben cerrarse ni redimensionarse.
BOOL is_chrome_window(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return FALSE;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return FALSE;
    PROCESSENTRY32 pe;
    pe.dwSize = sizeof(pe);
    BOOL found = FALSE;
    if (Process32First(snap, &pe)) {
        do {
            if (pe.th32ProcessID == pid) {
                found = (_stricmp(pe.szExeFile, "chrome.exe") == 0);
                break;
            }
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

// Devuelve la ventana principal del navegador Chrome (título "... - Google Chrome" y con
// barra de título). Se descartan las ventanas auxiliares de chrome.exe, p. ej. la burbuja
// de estado que muestra la URL al pasar el ratón sobre un enlace: también es una ventana
// Chrome_WidgetWin_1 visible, sin título, y antes el bot la confundía con el navegador.
HWND find_chrome_window() {
    HWND h = GetTopWindow(NULL);
    while (h != NULL) {
        char cls[256] = {0};
        char title[256] = {0};
        GetClassName(h, cls, sizeof(cls));
        GetWindowText(h, title, sizeof(title));
        LONG style = GetWindowLong(h, GWL_STYLE);
        if (strcmp(cls, "Chrome_WidgetWin_1") == 0 && IsWindowVisible(h) &&
            (style & WS_CAPTION) == WS_CAPTION && strstr(title, "Google Chrome") != NULL &&
            is_chrome_window(h)) {
            return h;
        }
        h = GetNextWindow(h, GW_HWNDNEXT);
    }
    return NULL;
}

// TRUE si la ventana en primer plano es la ventana principal de Chrome o DevTools
BOOL chrome_or_devtools_in_front() {
    HWND h = GetForegroundWindow();
    if (h == NULL || !is_chrome_window(h)) return FALSE;
    char title[256] = {0};
    GetWindowText(h, title, sizeof(title));
    return strstr(title, "Google Chrome") != NULL || strncmp(title, "DevTools", 8) == 0;
}

// Aparta el cursor al borde derecho de la pantalla para que no quede sobre un enlace
// de la página (eso crea la burbuja de estado de Chrome)
void park_cursor() {
    SetCursorPos(1915, 540);
    Sleep(300);
}

// Pone una ventana en primer plano aunque Windows bloquee SetForegroundWindow
// (pasa cuando el bot lo lanza el Programador de tareas y no el usuario)
BOOL force_foreground(HWND hwnd) {
    if (hwnd == NULL) return FALSE;
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    HWND fg = GetForegroundWindow();
    if (fg == hwnd) return TRUE;
    DWORD fgThread = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
    DWORD myThread = GetCurrentThreadId();
    BOOL attached = FALSE;
    if (fgThread != 0 && fgThread != myThread) {
        attached = AttachThreadInput(myThread, fgThread, TRUE);
    }
    // Pulsar y soltar Alt desbloquea el cambio de primer plano
    keybd_event(VK_MENU, 0, 0, 0);
    keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
    BringWindowToTop(hwnd);
    BOOL ok = SetForegroundWindow(hwnd);
    if (attached) AttachThreadInput(myThread, fgThread, FALSE);
    return ok;
}

// Función para verificar si una ventana específica está activa
BOOL is_window_active(const char* className, const char* windowTitle) {
    HWND hwnd = GetForegroundWindow();
    if (hwnd == NULL) return FALSE;
    
    char currentClassName[256] = {0};
    char currentTitle[256] = {0};
    
    GetClassName(hwnd, currentClassName, sizeof(currentClassName));
    GetWindowText(hwnd, currentTitle, sizeof(currentTitle));
    
    // Verificar clase si se proporciona
    if (className != NULL && strcmp(className, "") != 0) {
        if (strcmp(currentClassName, className) != 0) return FALSE;
    }
    
    // Verificar título si se proporciona
    if (windowTitle != NULL && strcmp(windowTitle, "") != 0) {
        // Buscar subcadena en el título de la ventana
        if (strstr(currentTitle, windowTitle) == NULL) return FALSE;
    }
    
    return TRUE;
}

// Función para activar una ventana específica
BOOL activate_window(const char* className, const char* windowTitle) {
    HWND hwnd = NULL;
    
    // Si ambos son NULL, usamos la ventana de primer plano actual
    if ((className == NULL || strcmp(className, "") == 0) && 
        (windowTitle == NULL || strcmp(windowTitle, "") == 0)) {
        return TRUE;
    }
    
    // Buscar por título exacto primero
    if (windowTitle != NULL && strcmp(windowTitle, "") != 0) {
        hwnd = FindWindow(className, windowTitle);
    }
    
    // Si no se encontró, buscar por título parcial
    if (hwnd == NULL && windowTitle != NULL && strcmp(windowTitle, "") != 0) {
        HWND hwndTemp = GetTopWindow(NULL);
        while (hwndTemp != NULL) {
            char title[256] = {0};
            char classNameBuf[256] = {0};
            
            GetWindowText(hwndTemp, title, sizeof(title));
            GetClassName(hwndTemp, classNameBuf, sizeof(classNameBuf));
            
            // Verificar si el título contiene la cadena buscada
            if (strstr(title, windowTitle) != NULL) {
                // Si se especificó className, verificar también
                if (className == NULL || strcmp(className, "") == 0 || strcmp(classNameBuf, className) == 0) {
                    hwnd = hwndTemp;
                    break;
                }
            }
            
            hwndTemp = GetNextWindow(hwndTemp, GW_HWNDNEXT);
        }
    }
    
    // Si no se encontró por título, buscar solo por clase
    if (hwnd == NULL && className != NULL && strcmp(className, "") != 0) {
        hwnd = FindWindow(className, NULL);
    }
    
    if (hwnd != NULL) {
        // Verificar si la ventana está minimizada
        if (IsIconic(hwnd)) {
            ShowWindow(hwnd, SW_RESTORE);
        }
        
        // Colocar la ventana en primer plano
        force_foreground(hwnd);
        Sleep(WAIT_TIME); // Esperar a que la ventana tome el foco
        
        return is_window_active(className, windowTitle);
    }
    
    return FALSE;
}

// Definiciones de teclas
void simulate_key(WORD key, DWORD flag) {
    INPUT input = {0};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = key;
    input.ki.dwFlags = flag;
    SendInput(1, &input, sizeof(INPUT));
}

// Función para presionar una tecla con verificación
BOOL press_key_with_verification(WORD key) {
    // Asegurar que tenemos el foco correcto antes de enviar teclas
    HWND hwndFocus = GetForegroundWindow();
    if (hwndFocus == NULL) return FALSE;
    
    log_message("Presionando tecla: 0x%X", key);
    
    simulate_key(key, 0);
    Sleep(KEY_DURATION); // Mantener tecla presionada por 1 segundo
    simulate_key(key, KEYEVENTF_KEYUP);
    Sleep(WAIT_TIME - KEY_DURATION); // Completar el tiempo de espera total
    
    return TRUE;
}

// Función para presionar una combinación de teclas
BOOL press_key_combination(WORD* keys, int keyCount) {
    // Asegurar que tenemos el foco correcto
    HWND hwndFocus = GetForegroundWindow();
    if (hwndFocus == NULL) return FALSE;
    
    log_message("Presionando combinación de %d teclas", keyCount);
    
    // Presionar todas las teclas
    for (int i = 0; i < keyCount; i++) {
        simulate_key(keys[i], 0);
        Sleep(100); // Pequeña pausa entre teclas
    }
    
    Sleep(KEY_DURATION); // Mantener combinación presionada
    
    // Soltar todas las teclas en orden inverso
    for (int i = keyCount - 1; i >= 0; i--) {
        simulate_key(keys[i], KEYEVENTF_KEYUP);
        Sleep(100); // Pequeña pausa entre teclas
    }
    
    Sleep(WAIT_TIME - KEY_DURATION); // Completar tiempo de espera
    
    return TRUE;
}

// Escribe texto rápidamente (solo letras minúsculas, dígitos y espacios)
void type_text_fast(const char* text) {
    log_message("Escribiendo texto: %s", text);
    for (const char* p = text; *p; p++) {
        WORD vk = 0;
        if (*p >= 'a' && *p <= 'z') vk = (WORD)(*p - 'a' + 'A');
        else if (*p >= '0' && *p <= '9') vk = (WORD)*p;
        else if (*p == ' ') vk = VK_SPACE;
        if (vk == 0) continue;
        simulate_key(vk, 0);
        Sleep(80);
        simulate_key(vk, KEYEVENTF_KEYUP);
        Sleep(80);
    }
}

// Función para hacer click con verificación
BOOL click_with_verification(int x, int y) {
    // Guardar posición original del cursor
    POINT originalPos;
    GetCursorPos(&originalPos);
    
    log_message("Click en posición: (%d, %d)", x, y);
    
    // Mover a la nueva posición
    SetCursorPos(x, y);
    Sleep(WAIT_TIME / 2); // Esperar a que el cursor llegue
    
    // Realizar click con duración de 1 segundo
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(CLICK_DURATION);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    
    // Completar tiempo de espera
    Sleep(WAIT_TIME - CLICK_DURATION);
    
    // Verificar que el cursor realmente se movió
    POINT currentPos;
    GetCursorPos(&currentPos);
    
    return (currentPos.x == x && currentPos.y == y);
}

// Abre una lista desplegable y elige una opción haciendo click en ella
void select_dropdown_option(int fieldX, int fieldY, int optionX, int optionY) {
    click_with_verification(fieldX, fieldY);
    click_with_verification(optionX, optionY);
}

// Función para presionar Ctrl + Shift + P con verificación
BOOL ctrl_shift_p() {
    WORD keys[] = {VK_CONTROL, VK_SHIFT, 0x50}; // Ctrl, Shift, P
    return press_key_combination(keys, 3);
}

// Función para reintentar una acción
BOOL retry_action(BOOL (*action)(), const char* actionName) {
    for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
        log_message("Intentando %s (intento %d de %d)...", actionName, attempt, MAX_RETRIES);
        if (action()) {
            log_message("%s completado exitosamente.", actionName);
            return TRUE;
        }
        log_message("Fallo en %s. Reintentando...", actionName);
        Sleep(WAIT_TIME); // Esperar antes de reintentar
    }
    log_message("ERROR: %s falló después de %d intentos.", actionName, MAX_RETRIES);
    return FALSE;
}

// Función para cerrar ventanas de Chrome
BOOL CALLBACK CloseChromeWindows(HWND hwnd, LPARAM lParam) {
    char className[256];
    GetClassName(hwnd, className, sizeof(className));
    if (strcmp(className, "Chrome_WidgetWin_1") == 0 && is_chrome_window(hwnd)) {
        SendMessage(hwnd, WM_CLOSE, 0, 0);
        Sleep(WAIT_TIME);
    }
    return TRUE;
}

// Función para verificar si VMware está en ejecución
BOOL is_vmware_running() {
    // Ventana principal de VMware Workstation 17 (clase VMUIFrame)
    if (FindWindow("VMUIFrame", NULL) != NULL) {
        return TRUE;
    }

    HWND hwnd = FindWindow("VMwareUnityHostWndClass", NULL);
    if (hwnd != NULL) {
        return TRUE;
    }
    
    // También verificar la ventana principal de VMware
    hwnd = FindWindow(NULL, "VMware Workstation");
    return (hwnd != NULL);
}

// Función para obtener la última ruta de máquina virtual
char* get_last_vm_path() {
    static char vmx_path[1024] = {0};
    char prefs_path[MAX_PATH];
    sprintf(prefs_path, "%s\\AppData\\Roaming\\VMware\\preferences.ini", getenv("USERPROFILE"));

    FILE* prefs = fopen(prefs_path, "r");
    if (!prefs) return NULL;

    char line[1024];
    while (fgets(line, sizeof(line), prefs)) {
        if (strncmp(line, "pref.mruVM0 =", 13) == 0) {
            char* start = strchr(line, '=');
            if (start) {
                start += 2; // skip "= "
                char* end = strchr(start, '\n');
                if (end) *end = 0;
                strncpy(vmx_path, start, sizeof(vmx_path)-1);
                fclose(prefs);
                return vmx_path;
            }
        }
    }
    fclose(prefs);
    return NULL;
}

// Funciones para acciones específicas que se pueden reintentar
BOOL launch_chrome() {
    park_cursor();
    char command[1024];
    sprintf(command, "\"%s\" --new-window \"%s\" --window-size=1200,720 --window-position=0,0", CHROME_PATH, URL);
    WinExec(command, SW_SHOW);
    Sleep(WAIT_TIME * 2); // Esperar más tiempo para que Chrome inicie
    
    // Verificar que Chrome está abierto
    return activate_window("Chrome_WidgetWin_1", "Amazon");
}

BOOL maximize_window() {
    HWND hwnd = GetForegroundWindow();
    if (hwnd == NULL) return FALSE;
    
    // Win + Up sobre una ventana ya maximizada la acopla a media pantalla y abre
    // el asistente de acoplamiento de Windows 11, por eso se maximiza directamente.
    log_message("Maximizando ventana");
    ShowWindow(hwnd, SW_MAXIMIZE);
    Sleep(WAIT_TIME);
    
    // Verificar que la ventana se maximizó
    WINDOWPLACEMENT wp = { sizeof(WINDOWPLACEMENT) };
    GetWindowPlacement(hwnd, &wp);
    
    return (wp.showCmd == SW_SHOWMAXIMIZED);
}

// Busca una ventana de DevTools desacoplada (título "DevTools - ...") de chrome.exe
HWND find_devtools_window() {
    HWND h = GetTopWindow(NULL);
    while (h != NULL) {
        char title[256] = {0};
        GetWindowText(h, title, sizeof(title));
        if (strncmp(title, "DevTools", 8) == 0 && IsWindowVisible(h) && is_chrome_window(h)) {
            return h;
        }
        h = GetNextWindow(h, GW_HWNDNEXT);
    }
    return NULL;
}

// Espera hasta timeout_ms a que exista la ventana de DevTools y la pone al frente
BOOL wait_and_focus_devtools(int timeout_ms) {
    for (int waited = 0; waited <= timeout_ms; waited += 1000) {
        HWND dt = find_devtools_window();
        if (dt != NULL) {
            if (IsIconic(dt)) ShowWindow(dt, SW_RESTORE);
            force_foreground(dt);
            Sleep(2000);
            if (is_window_active("Chrome_WidgetWin_1", "DevTools")) return TRUE;
        }
        Sleep(1000);
    }
    return FALSE;
}

BOOL open_devtools() {
    // Si DevTools ya está abierto (p. ej. tardó en abrir en un intento anterior),
    // no volver a pulsar Ctrl + Shift + J porque lo cerraría.
    if (wait_and_focus_devtools(0)) {
        log_message("DevTools ya estaba abierto.");
        return TRUE;
    }

    park_cursor();
    HWND chrome = find_chrome_window();
    if (chrome == NULL) {
        log_message("No se encontró la ventana principal de Chrome.");
        return FALSE;
    }
    force_foreground(chrome);
    Sleep(2000);

    WORD keys[] = {VK_CONTROL, VK_SHIFT, 0x4A}; // Ctrl + Shift + J
    press_key_combination(keys, 3);

    // Esperar hasta 60 s a que se abra DevTools (amazon.com puede tardar en cargar)
    if (wait_and_focus_devtools(60000)) {
        return TRUE;
    }

    // Las versiones nuevas de Chrome pueden abrir DevTools acoplado (dentro de la
    // ventana del navegador). Se desacopla con el menú de comandos:
    // Ctrl + Shift + P -> "undock" -> Enter ("Undock into separate window")
    // Si el foco no está en DevTools, Ctrl + Shift + P abre el diálogo de impresión
    // del sistema: en ese caso se cierra con Escape y NO se pulsa Enter.
    log_message("DevTools está acoplado. Desacoplando con el menú de comandos...");
    force_foreground(chrome);
    Sleep(1000);
    if (!chrome_or_devtools_in_front()) {
        log_message("Chrome no está en primer plano. No se envían teclas para no escribir en otra ventana.");
        return FALSE;
    }
    HWND before = GetForegroundWindow();
    WORD cmdKeys[] = {VK_CONTROL, VK_SHIFT, 0x50}; // Ctrl + Shift + P
    press_key_combination(cmdKeys, 3);
    if (GetForegroundWindow() != before) {
        log_message("Se abrió otra ventana (diálogo de impresión). Cancelando con Escape.");
        press_key_with_verification(VK_ESCAPE);
        return FALSE;
    }
    type_text_fast("undock");
    Sleep(2000);
    press_key_with_verification(VK_RETURN);

    // Verificar que estamos en DevTools
    return wait_and_focus_devtools(10000);
}

BOOL activate_vmware() {
    return activate_window("VMUIFrame", "VMware Workstation");
}

// Cuenta las ventanas del navegador Chrome (título "... - Google Chrome"). Al iniciar el
// scraping, Web Scraper abre una ventana nueva, así que este número aumenta.
int count_browser_windows() {
    int count = 0;
    HWND h = GetTopWindow(NULL);
    while (h != NULL) {
        char cls[256] = {0};
        char title[256] = {0};
        GetClassName(h, cls, sizeof(cls));
        GetWindowText(h, title, sizeof(title));
        LONG style = GetWindowLong(h, GWL_STYLE);
        if (strcmp(cls, "Chrome_WidgetWin_1") == 0 && IsWindowVisible(h) &&
            (style & WS_CAPTION) == WS_CAPTION && strstr(title, "Google Chrome") != NULL &&
            is_chrome_window(h)) {
            count++;
        }
        h = GetNextWindow(h, GW_HWNDNEXT);
    }
    return count;
}

// Activa DevTools y hace un click; FALSE si no se pudo activar la ventana
BOOL devtools_click(int x, int y, const char* what) {
    if (!activate_window("Chrome_WidgetWin_1", "DevTools")) {
        log_message("Error: No se pudo activar DevTools para: %s", what);
        return FALSE;
    }
    log_message("%s", what);
    click_with_verification(x, y);
    return TRUE;
}

// Selecciona el sitemap, configura los tiempos e inicia el scraping.
// Devuelve TRUE solo si se abrió la ventana de scraping de Web Scraper.
BOOL configure_and_start_scrape() {
    // Botón "Sitemaps" (regresa a la lista de sitemaps)
    if (!devtools_click(52, 70, "Botón Sitemaps")) return FALSE;
    Sleep(WAIT_TIME);

    // Sitemap de este bot en la lista
    if (!devtools_click(SITEMAP_X, SITEMAP_Y, "Seleccionar sitemap")) return FALSE;
    Sleep(WAIT_TIME);

    // Opción "Scrape" (inglés, x 240-320) / "Extraer datos" (español, x 266-381).
    // x=296 cae dentro del botón en ambos idiomas.
    if (!devtools_click(296, 70, "Opción Scrape / Extraer datos")) return FALSE;
    Sleep(WAIT_TIME);

    // "Request interval" / "Intervalo entre solicitudes" = 5s
    if (!devtools_click(960, 117, "Abrir lista Request interval")) return FALSE;
    click_with_verification(300, 256); // opción "5s"

    // "Page load delay" / "Retardo de carga de página" = 4s
    if (!devtools_click(960, 161, "Abrir lista Page load delay")) return FALSE;
    click_with_verification(300, 273); // opción "4s"

    // Botón "Start scraping" / "Iniciar extracción de datos"
    int before = count_browser_windows();
    if (!devtools_click(117, 214, "Botón Start scraping")) return FALSE;
    park_cursor();

    // Web Scraper abre una ventana nueva de Chrome al empezar
    for (int waited = 0; waited < 30000; waited += 1000) {
        if (count_browser_windows() > before) {
            return TRUE;
        }
        Sleep(1000);
    }
    log_message("No se abrió la ventana de scraping de Web Scraper.");
    return FALSE;
}

// Función principal -- Flujo del programa
int main() {
    // Inicializar el archivo de log
    init_log();
    
    log_message("Iniciando proceso de scraping del sitemap %d...", SITEMAP_NUMBER);

    // Cerrar todas las ventanas de Chrome existentes
    log_message("Cerrando ventanas de Chrome existentes...");
    for (int i = 0; i < 5; ++i) {
        EnumWindows(CloseChromeWindows, 0);
        Sleep(WAIT_TIME);
    }
    
    // Lanzar Chrome con reintento
    if (!retry_action(launch_chrome, "Lanzar Chrome")) {
        log_message("Error crítico: No se pudo iniciar Chrome después de varios intentos");
        close_log();
        return 1;
    }
    
    // Maximizar ventana con reintento
    if (!retry_action(maximize_window, "Maximizar ventana")) {
        log_message("Error crítico: No se pudo maximizar la ventana");
        close_log();
        return 1;
    }
    
    // Obtener ventana de Chrome y forzar tamaño
    park_cursor();
    HWND hwnd = find_chrome_window();
    if (hwnd == NULL) {
        log_message("Error crítico: No se encontró la ventana de Chrome");
        close_log();
        return 1;
    }
    
    SetWindowPos(hwnd, HWND_TOP, WIN_X, WIN_Y, WIN_WIDTH, WIN_HEIGHT, SWP_SHOWWINDOW);
    force_foreground(hwnd);
    Sleep(WAIT_TIME);
    
    // Abrir DevTools con reintento
    if (!retry_action(open_devtools, "Abrir DevTools")) {
        log_message("Error crítico: No se pudo abrir DevTools");
        close_log();
        return 1;
    }
    
    // Maximizar DevTools
    if (!retry_action(maximize_window, "Maximizar DevTools")) {
        log_message("Error crítico: No se pudo maximizar DevTools");
        close_log();
        return 1;
    }
    
    log_message("Navegando a WebScraper...");
    
    // Secuencia de clicks para configurar el scraping
    // Cada click se hace con verificación y tiempo de espera
    
    // Cerrar el aviso "DevTools is now available in Spanish" (botón "Don't show again").
    // Si el aviso no aparece, este click cae en la pestaña Performance (inofensivo).
    if (!activate_window("Chrome_WidgetWin_1", "DevTools")) {
        log_message("Error crítico: No se pudo activar la ventana de DevTools");
        close_log();
        return 1;
    }
    click_with_verification(365, 47);
    Sleep(WAIT_TIME);
    
    // Click en la pestaña de web scraper
    if (!activate_window("Chrome_WidgetWin_1", "DevTools")) {
        log_message("Error: No se pudo activar la ventana para la pestaña Web Scraper");
        close_log();
        return 1;
    }
    click_with_verification(847, 37);
    Sleep(WAIT_TIME);
    
    // Selecciona el sitemap, configura e inicia el scraping (hasta 3 intentos)
    BOOL scrape_ok = FALSE;
    for (int attempt = 1; attempt <= MAX_RETRIES && !scrape_ok; attempt++) {
        log_message("Configurando e iniciando scraping (intento %d de %d)...", attempt, MAX_RETRIES);
        scrape_ok = configure_and_start_scrape();
    }
    if (scrape_ok) {
        log_message("Scraping iniciado: se abrió la ventana de Web Scraper. Esperando 20 segundos...");
        Sleep(20000);
    } else {
        log_message("ERROR: No se pudo iniciar el scraping del sitemap %d después de %d intentos.", SITEMAP_NUMBER, MAX_RETRIES);
    }
    
    log_message("Iniciando VMware Workstation...");
    

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

    //Validar que no exista una instancia activa del programa
    // En caso de haberla, no abrir una nueva y hacer tab y enter

    if (is_vmware_running()) {
        log_message("VMware ya está en ejecución, no se abrirá una nueva instancia.");
        // Hacer Tab y Enter
        press_key_with_verification(VK_TAB);
        press_key_with_verification(VK_RETURN);
    } else {
        // Abrir VMware Workstation y ejecutar la última VM
        const char* vmware_path = "C:\\Program Files (x86)\\VMware\\VMware Workstation\\vmware.exe";
        char* last_vmx = get_last_vm_path();
        char vmware_cmd[2048];
        
        if (last_vmx && strlen(last_vmx) > 0) {
            sprintf(vmware_cmd, "\"%s\" -x \"%s\"", vmware_path, last_vmx);
            log_message("Ejecutando VM: %s", last_vmx);
        } else {
            sprintf(vmware_cmd, "\"%s\"", vmware_path);
            log_message("No se encontró VM reciente, abriendo VMware sin VM");
        }
        
        WinExec(vmware_cmd, SW_SHOW);
        
        // Esperar a que se abra VMware y verificar que está activo
        log_message("Esperando a que se inicie VMware...");
        Sleep(WAIT_TIME * 2);
        
        // Intentar activar la ventana de VMware
        if (!retry_action(activate_vmware, "Activar VMware")) {
            log_message("Error: No se pudo activar VMware, pero continuando...");
        }
        
        // Esperar a que la máquina virtual se inicie
        log_message("Esperando a que la máquina virtual se inicie (30 segundos)...");
        Sleep(30000);

        // Interactuar con la VM
        if (!activate_window("VMUIFrame", "VMware Workstation")) {
            log_message("Error: No se pudo activar la ventana de VMware para interacción");
        }
    }
    // Esperar a que la VM termine de iniciar
    log_message("Esperando a que la VM termine de iniciar (1 minuto)...");
    Sleep(60000);
    

    // Cerrar el archivo de log
    press_key_with_verification(VK_RETURN);
    log_message("Enviando secuencia de teclas a la VM: Tab");
    press_key_with_verification(VK_TAB);
    log_message("Enviando secuencia de teclas a la VM: Space");
    press_key_with_verification(VK_SPACE);
    
    // Esperar a que la VM termine de iniciar
    log_message("Esperando a que la VM termine de iniciar (1 minuto)...");
    Sleep(60000);
    

    // Cerrar el archivo de log
    close_log();
    
    return scrape_ok ? 0 : 2;
}
