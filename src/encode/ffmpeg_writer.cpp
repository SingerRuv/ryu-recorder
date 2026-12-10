#include "ffmpeg_writer.h"

#include <vector>

static std::wstring Widen(const char* text) {
    std::wstring out;
    while (*text) out.push_back(static_cast<wchar_t>(*text++));
    return out;
}

FfmpegWriter::~FfmpegWriter() {
    if (stdinWrite_) CloseHandle(stdinWrite_);
    if (process_) CloseHandle(process_);
}

std::wstring FfmpegWriter::FindFfmpeg() {
    wchar_t buffer[MAX_PATH];
    const DWORD len = GetEnvironmentVariableW(L"RYU_FFMPEG", buffer, MAX_PATH);
    if (len > 0 && len < MAX_PATH) return buffer;

    if (GetFileAttributesW(L"C:\\ffmpeg\\bin\\ffmpeg.exe") != INVALID_FILE_ATTRIBUTES) {
        return L"C:\\ffmpeg\\bin\\ffmpeg.exe";
    }

    wchar_t found[MAX_PATH];
    if (SearchPathW(nullptr, L"ffmpeg.exe", nullptr, MAX_PATH, found, nullptr) > 0) {
        return found;
    }
    return L"ffmpeg.exe";
}

bool FfmpegWriter::HasQsv(const std::wstring& ffmpeg) {
    int exitCode = 1;
    const std::wstring cmd =
        L"\"" + ffmpeg + L"\" -hide_banner -loglevel quiet"
        L" -f lavfi -i color=black:s=64x64:d=0.1 -c:v h264_qsv -f null -";
    // Plazo corto: si ffmpeg se cuelga, no debe bloquear el arranque.
    Run(cmd, exitCode, 10000);
    return exitCode == 0;
}

bool FfmpegWriter::Run(const std::wstring& commandLine, int& exitCode, DWORD timeoutMs) {
    STARTUPINFOW si = {};
    si.cb = sizeof(si);

    // En una app sin consola los handles estandar no existen: solo se heredan
    // si son validos.
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    const bool haveStd = in && in != INVALID_HANDLE_VALUE &&
                         out && out != INVALID_HANDLE_VALUE &&
                         err && err != INVALID_HANDLE_VALUE;
    if (haveStd) {
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = in;
        si.hStdOutput = out;
        si.hStdError = err;
    }

    PROCESS_INFORMATION pi = {};
    std::wstring cmd = commandLine;
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, haveStd, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &pi)) {
        exitCode = -1;
        return false;
    }
    WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD code = 1;
    if (!GetExitCodeProcess(pi.hProcess, &code) || code == STILL_ACTIVE) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 2000);
        code = 1;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    exitCode = static_cast<int>(code);
    return code == 0;
}

bool FfmpegWriter::StartVideo(const std::wstring& ffmpeg, int width, int height, int fps,
                              const char* pixelFormat, const std::wstring& encoderArgs,
                              const std::wstring& output, std::wstring& error) {
    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = nullptr;
    HANDLE writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
        error = L"No se pudo crear la tuberia hacia ffmpeg.";
        return false;
    }
    SetHandleInformation(writePipe, HANDLE_FLAG_INHERIT, 0);

    const std::wstring cmd =
        L"\"" + ffmpeg + L"\" -hide_banner -loglevel error -y"
        L" -f rawvideo -pixel_format " + Widen(pixelFormat) +
        L" -video_size " + std::to_wstring(width) + L"x" + std::to_wstring(height) +
        L" -framerate " + std::to_wstring(fps) +
        L" -i pipe:0 -an " + encoderArgs + L" \"" + output + L"\"";

    HANDLE log = CreateFileW(L"ryu_ffmpeg.log", GENERIC_WRITE, FILE_SHARE_READ, &sa,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log == INVALID_HANDLE_VALUE) {
        log = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = readPipe;
    si.hStdOutput = log;
    si.hStdError = log;

    PROCESS_INFORMATION pi = {};
    std::wstring mutableCmd = cmd;
    // Grupo propio: Ctrl+C en la consola no debe matar a ffmpeg a mitad de escritura.
    // CREATE_NO_WINDOW: al lanzarse desde una app sin consola, ffmpeg abriria una.
    const BOOL ok = CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                                   CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW,
                                   nullptr, nullptr, &si, &pi);
    CloseHandle(readPipe);
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);

    if (!ok) {
        CloseHandle(writePipe);
        error = L"No se pudo iniciar ffmpeg.";
        return false;
    }

    CloseHandle(pi.hThread);
    process_ = pi.hProcess;
    stdinWrite_ = writePipe;
    return true;
}

bool FfmpegWriter::WriteVideo(const uint8_t* data, size_t size) {
    DWORD written = 0;
    return WriteFile(stdinWrite_, data, static_cast<DWORD>(size), &written, nullptr) && written == size;
}

bool FfmpegWriter::FinishVideo(int& exitCode) {
    if (stdinWrite_) {
        CloseHandle(stdinWrite_);
        stdinWrite_ = nullptr;
    }
    if (!process_) {
        exitCode = -1;
        return false;
    }

    if (WaitForSingleObject(process_, 30000) != WAIT_OBJECT_0) {
        TerminateProcess(process_, 1);
        WaitForSingleObject(process_, 5000);
    }

    DWORD code = 1;
    GetExitCodeProcess(process_, &code);
    CloseHandle(process_);
    process_ = nullptr;
    exitCode = static_cast<int>(code);
    return code == 0;
}
