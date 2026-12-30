#define SECURITY_WIN32
#include "reminder.h"
#include <objbase.h>
#include <secext.h>
#include <initguid.h>
#include <mstask.h>

static constexpr auto title = L"OneClick Reminder Legacy Check";

static void require(HRESULT result, const wchar_t *operation) {
    if (SUCCEEDED(result))
        return;
    wchar_t message[384];
    wsprintfW(message, L"%s failed (0x%08X). Check the Task Scheduler service, permissions "
                       L"and whether a task with this name already exists.", operation, result);
    MessageBoxW(nullptr, message, title, MB_ICONERROR);
    ExitProcess(1);
}

extern "C" void start() {
    static wchar_t exe[MAX_PATH], folder[MAX_PATH], user[512], prompt[1024];
    DWORD n = GetModuleFileNameW(nullptr, folder, MAX_PATH);
    require(n && n < MAX_PATH ? S_OK : E_INVALIDARG, L"Read installation path");
    while (n && folder[n - 1] != '\\')
        --n;
    folder[n] = 0;
    require(n && n + 21 < MAX_PATH ? S_OK : E_INVALIDARG, L"Check installation path");
    lstrcpyW(exe, folder);
    lstrcatW(exe, L"OneClickReminder.exe");
    require(GetFileAttributesW(exe) != INVALID_FILE_ATTRIBUTES ? S_OK : E_FAIL, L"Find OneClickReminder.exe");
    ULONG length = 512;
    if (!GetUserNameExW(NameSamCompatible, user, &length))
        require(HRESULT_FROM_WIN32(GetLastError()), L"Identify current operator");
    wsprintfW(prompt, L"Schedule a check every 30 minutes while %s is logged on?\n\n%s\n\n"
                      L"A stopped reminder will restart. No password is stored.", user, exe);
    if (MessageBoxW(nullptr, prompt, title, MB_YESNO | MB_ICONQUESTION) != IDYES)
        ExitProcess(0);

    require(CoInitialize(nullptr), L"Initialize COM");
    ITaskScheduler *scheduler;
    require(CoCreateInstance(CLSID_CTaskScheduler, nullptr, CLSCTX_INPROC_SERVER,
        IID_ITaskScheduler, reinterpret_cast<void **>(&scheduler)), L"Open Task Scheduler");
    ITask *task;
    require(scheduler->NewWorkItem(title, CLSID_CTask, IID_ITask,
        reinterpret_cast<IUnknown **>(&task)), L"Create new task");
    require(task->SetApplicationName(exe), L"Set executable");
    require(task->SetParameters(L"--check"), L"Set arguments");
    require(task->SetWorkingDirectory(folder), L"Set folder");
    require(task->SetFlags(TASK_FLAG_INTERACTIVE | TASK_FLAG_RUN_ONLY_IF_LOGGED_ON), L"Set interactive mode");
    require(task->SetAccountInformation(user, nullptr), L"Set operator account");
    require(task->SetMaxRunTime(120000), L"Set check timeout");

    SYSTEMTIME today;
    GetLocalTime(&today);
    TASK_TRIGGER daily{};
    daily.cbTriggerSize = sizeof(daily);
    daily.wBeginYear = today.wYear;
    daily.wBeginMonth = today.wMonth;
    daily.wBeginDay = today.wDay;
    daily.TriggerType = TASK_TIME_TRIGGER_DAILY;
    daily.Type.Daily.DaysInterval = 1;
    daily.MinutesInterval = 30;
    daily.MinutesDuration = 1440;
    ITaskTrigger *trigger;
    WORD index;
    require(task->CreateTrigger(&index, &trigger), L"Create trigger");
    require(trigger->SetTrigger(&daily), L"Set 30-minute repetition");
    trigger->Release();
    IPersistFile *file;
    require(task->QueryInterface(__uuidof(IPersistFile), reinterpret_cast<void **>(&file)), L"Prepare task");
    require(file->Save(nullptr, TRUE), L"Save scheduled check");
    file->Release();
    task->Release();
    require(scheduler->Activate(title, IID_ITask, reinterpret_cast<IUnknown **>(&task)), L"Read back saved task");
    require(task->GetTrigger(0, &trigger), L"Read back trigger");
    TASK_TRIGGER saved{};
    saved.cbTriggerSize = sizeof(saved);
    require(trigger->GetTrigger(&saved), L"Read saved repetition");
    require(saved.TriggerType == TASK_TIME_TRIGGER_DAILY && saved.Type.Daily.DaysInterval == 1 &&
            !saved.wStartHour && !saved.wStartMinute && saved.MinutesInterval == 30 &&
            saved.MinutesDuration == 1440 ? S_OK : E_FAIL, L"Verify saved schedule");
    trigger->Release();
    task->Release();
    scheduler->Release();
    CoUninitialize();
    MessageBoxW(nullptr, L"Check installed for :00 and :30 every hour. Keep the Startup shortcut "
                         L"for immediate logon startup.", title, MB_ICONINFORMATION);
    ExitProcess(0);
}
