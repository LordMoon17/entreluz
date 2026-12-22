// entreluz.exe [--modo MODO] <programa> [argumentos]
// Abre el programa con la capa de Entreluz activada solo para el y sus hijos.
// Sin --modo, se lee de "modo.txt", junto a este .exe. Los modos estan en src/capa/capa.cpp.
//   En Steam:  "D:\Entreluz-capa\entreluz.exe" "C:\...\jugar.exe" %command% -force-vulkan
// No toca el registro, el controlador ni los archivos del juego. Si algo falla al
// preparar la capa, el programa se abre igualmente, sin ella.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
using std::wstring;

static wstring variable(const wchar_t* n) {
    static wchar_t b[32768];
    const DWORD k = GetEnvironmentVariableW(n, b, ARRAYSIZE(b));
    return k && k < ARRAYSIZE(b) ? wstring(b, k) : wstring();
}

// Salta un argumento sin alterar las comillas del resto.
static const wchar_t* saltar(const wchar_t* p) {
    bool comillas = false;
    for (; *p && (comillas || (*p != L' ' && *p != L'\t')); ++p)
        if (*p == L'"') comillas = !comillas;
    while (*p == L' ' || *p == L'\t') ++p;
    return p;
}

constexpr const char* kModos[] = {"alterna", "copia", "paso", "auto", "genera", "prueba"};

static bool existe(const wstring& r) { return GetFileAttributesW(r.c_str()) != INVALID_FILE_ATTRIBUTES; }

static wstring leerModo(const wstring& ruta) {
    char b[32]{};
    if (FILE* f = _wfopen(ruta.c_str(), L"rb")) {
        const size_t n = fread(b, 1, sizeof b - 1, f);
        fclose(f);
        std::string s(b, n);
        for (const char* m : kModos)
            if (s.rfind(m, 0) == 0) return wstring(m, m + strlen(m));
    }
    return L"no";
}

static wstring sumar(const wstring& nuevo, const wstring& anterior) {
    return anterior.empty() ? nuevo : nuevo + L";" + anterior;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    wchar_t yo[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, yo, MAX_PATH);
    const wstring dir = n && n < MAX_PATH ? wstring(yo).substr(0, wstring(yo).rfind(L'\\') + 1) : wstring();
    const wchar_t* resto = saltar(GetCommandLineW());
    wstring modo = leerModo(dir + L"modo.txt");
    if (!wcsncmp(resto, L"--modo ", 7)) {
        const wchar_t* valor = saltar(resto);
        resto = saltar(valor);
        modo.assign(valor, resto);
        while (!modo.empty() && (modo.back() == L' ' || modo.back() == L'\t')) modo.pop_back();
        bool vale = false;
        for (const char* m : kModos) vale |= modo == wstring(m, m + strlen(m));
        if (!vale) modo = L"no";
    }
    if (!*resto) {
        MessageBoxW(nullptr, (L"Falta el programa. Modo actual: " + modo).c_str(), L"Entreluz", MB_ICONINFORMATION);
        return 1;
    }

    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t fecha[32];
    wsprintfW(fecha, L"%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    const wstring registros = dir + L"registros\\";
    CreateDirectoryW(registros.c_str(), nullptr);

    wstring registro;
    if (modo != L"no" && existe(dir + L"entreluz_capa.dll") && existe(dir + L"VkLayer_entreluz.json")) {
        registro = registros + fecha + L"-" + modo + L".tsv";
        // VK_LAYER_PATH, si existe, anula a VK_ADD_LAYER_PATH: se amplia la que mande.
        const wchar_t* ruta = variable(L"VK_LAYER_PATH").empty() ? L"VK_ADD_LAYER_PATH" : L"VK_LAYER_PATH";
        SetEnvironmentVariableW(ruta, sumar(dir.substr(0, dir.size() - 1), variable(ruta)).c_str());
        SetEnvironmentVariableW(L"VK_INSTANCE_LAYERS", sumar(L"VK_LAYER_ENTRELUZ_fotogramas", variable(L"VK_INSTANCE_LAYERS")).c_str());
        SetEnvironmentVariableW(L"ENTRELUZ_MODO", modo.c_str());
        SetEnvironmentVariableW(L"ENTRELUZ_REGISTRO", registro.c_str());
        if (modo == L"prueba") {  // seis trios de imagenes para revisar la calidad: unos 110 MB a 1080p
            const wstring capturas = registros + fecha + L"-capturas";
            if (CreateDirectoryW(capturas.c_str(), nullptr)) SetEnvironmentVariableW(L"ENTRELUZ_CAPTURAS", capturas.c_str());
        }
    } else if (modo != L"no") modo = L"faltan-archivos";

    wstring linea(resto);
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    const ULONGLONG inicio = GetTickCount64();
    if (!CreateProcessW(nullptr, linea.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        const DWORD e = GetLastError();
        MessageBoxW(nullptr, (L"No se pudo abrir:\n" + linea + L"\nCodigo " + std::to_wstring(e)).c_str(), L"Entreluz", MB_ICONERROR);
        return 1;
    }
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD rc = 1;
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hProcess);

    // Una linea por partida: fecha, modo, segundos, codigo de salida y si la capa llego a cargarse.
    if (FILE* f = _wfopen((registros + L"partidas.tsv").c_str(), L"ab")) {
        fprintf(f, "%ls\t%ls\t%llu\t0x%08lx\t%s\r\n", fecha, modo.c_str(), (GetTickCount64() - inicio) / 1000, rc,
                registro.empty() ? "sin capa" : existe(registro) ? "capa cargada" : "CAPA NO CARGADA");
        fclose(f);
    }
    return (int)rc;
}
