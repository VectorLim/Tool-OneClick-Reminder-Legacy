Option Explicit
Dim shell, fs, folder, exe, link, shortcut, answer
Set shell = CreateObject("WScript.Shell")
Set fs = CreateObject("Scripting.FileSystemObject")
folder = fs.GetParentFolderName(WScript.ScriptFullName)
exe = fs.BuildPath(folder, "OneClickReminder.exe")
link = fs.BuildPath(shell.SpecialFolders("Startup"), "OneClick Reminder Legacy.lnk")
If fs.FileExists(link) Then
    Set shortcut = shell.CreateShortcut(link)
    If StrComp(shortcut.TargetPath, exe, vbTextCompare) <> 0 Then
        MsgBox "A different reminder already owns this shortcut: " & shortcut.TargetPath, vbExclamation
        WScript.Quit 1
    End If
    answer = MsgBox("Remove automatic startup for this user?", vbYesNo + vbQuestion)
    If answer = vbYes Then fs.DeleteFile link
Else
    If Not fs.FileExists(exe) Then
        MsgBox "Extract the EXE beside this script first.", vbCritical
        WScript.Quit 1
    End If
    answer = MsgBox("Start this reminder at logon for the current user?" & vbCrLf & exe, vbYesNo + vbQuestion)
    If answer = vbYes Then
        Set shortcut = shell.CreateShortcut(link)
        shortcut.TargetPath = exe
        shortcut.WorkingDirectory = folder
        shortcut.Save
    End If
End If
