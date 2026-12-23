#Requires AutoHotkey v2.0
#SingleInstance Force

; ===== State (all OFF by default) =====
robloxActive := IsRobloxActive()

lockActive := false
macroHoldingRmb := false
userHolding := false

rSpamming := false
rSentDown := false

comboRunning := false
comboStep := 0
comboKeyDown := false
comboActiveKey := ""
comboSequence := ["3", "x", "z", "1", "c", "x", "z"]
comboHoldsMs := [50, 50, 50, 50, 50, 50, 50] ; hold for 3, x, z, 1, c, x, z
comboGapsMs := [0, 500, 0, 300, 500, 500] ; 3->x, x->z, z->1, 1->c, c->x, x->z

f1Down := false
spamKeyDown := false
comboTriggerDown := false

; ===== HUD (top-right, click-through, no focus steal) =====
hud := Gui("+AlwaysOnTop -Caption +ToolWindow +E0x20")
hud.BackColor := "14161A"
hud.MarginX := 12
hud.MarginY := 8
hud.SetFont("s9 w600", "Segoe UI")

hud.AddText("x12 y8 w95 cCBD5E1", "F1  Lock RMB")
txtLock := hud.AddText("x112 y8 w68 Right c6B7280", "● OFF")

hud.AddText("x12 y+6 w95 cCBD5E1", "MB4  Spam R")
txtSpam := hud.AddText("x112 yp w68 Right c6B7280", "● OFF")

hud.AddText("x12 y+6 w95 cCBD5E1", "MB5  Combo")
txtCombo := hud.AddText("x112 yp w68 Right c6B7280", "● OFF")

; Rounded corners on Windows 11 (safe no-op on older Windows)
DllCall("dwmapi\DwmSetWindowAttribute", "Ptr", hud.Hwnd, "UInt", 33, "Int*", 2, "UInt", 4)

hud.Show("NoActivate AutoSize Hide")
hud.GetPos(, , &hudW)
hud.Show("NoActivate x" (A_ScreenWidth - hudW - 14) " y14")
WinSetTransparent(225, hud.Hwnd)

; ===== Instant foreground window hook =====
winEventCb := CallbackCreate(OnForegroundChange, , 7)
winEventHook := DllCall("SetWinEventHook"
    , "UInt", 0x0003 ; EVENT_SYSTEM_FOREGROUND
    , "UInt", 0x0003
    , "Ptr", 0
    , "Ptr", winEventCb
    , "UInt", 0
    , "UInt", 0
    , "UInt", 0x0000 ; WINEVENT_OUTOFCONTEXT
    , "Ptr")

OnExit(Cleanup)

; ===== Hotkeys =====
#HotIf robloxActive
*F1::OnF1Down()
*XButton1::OnSpamKeyDown()
*XButton2::OnComboKeyDown()
#HotIf

#HotIf f1Down
*F1 Up::OnF1Up()
#HotIf

#HotIf spamKeyDown
*XButton1 Up::OnSpamKeyUp()
#HotIf

#HotIf comboTriggerDown
*XButton2 Up::OnComboKeyUp()
#HotIf

#HotIf robloxActive && (macroHoldingRmb || rSpamming || comboRunning)
~*!Tab::PauseOnLeave()
~*LWin::PauseOnLeave()
~*RWin::PauseOnLeave()
#HotIf

#HotIf robloxActive && lockActive
$*RButton::OnPhysicalRButtonDown()
#HotIf

#HotIf userHolding
$*RButton Up::OnPhysicalRButtonUp()
#HotIf

; ===== Focus tracking =====
IsRobloxActive() {
    return WinActive("ahk_exe RobloxPlayerBeta.exe") || WinActive("ahk_exe Windows10Universal.exe")
}

OnForegroundChange(hWinEventHook, event, hwnd, idObject, idChild, dwEventThread, dwmsEventTime) {
    SyncRobloxFocus()
}

SyncRobloxFocus() {
    global robloxActive
    robloxActive := IsRobloxActive()
    if (!robloxActive)
        PauseOnLeave()
}

PauseOnLeave() {
    ; Keep F1 & F2 armed (ON), only release active holds/spam cleanly
    ReleaseMacroRmb()
    StopSpamR()
    StopCombo()
}

; ===== F1 / F2 (debounced against key auto-repeat) =====
OnF1Down() {
    global f1Down, lockActive
    if (f1Down)
        return
    f1Down := true
    SetLock(!lockActive)
}

OnF1Up() {
    global f1Down
    f1Down := false
}

OnSpamKeyDown() {
    global spamKeyDown, rSpamming
    if (spamKeyDown)
        return
    spamKeyDown := true

    if (rSpamming) {
        StopSpamR()
    } else {
        rSpamming := true
        UpdateHud()
        SpamRTick()
        SetTimer(SpamRTick, 5)
    }
}

OnSpamKeyUp() {
    global spamKeyDown
    spamKeyDown := false
}

OnComboKeyDown() {
    global comboTriggerDown, comboRunning, comboStep, comboKeyDown, comboActiveKey
    if (comboTriggerDown)
        return
    comboTriggerDown := true

    if (comboRunning)
        return

    comboRunning := true
    comboStep := 1
    comboKeyDown := false
    comboActiveKey := ""
    UpdateHud()
    ComboTick()
}

OnComboKeyUp() {
    global comboTriggerDown
    comboTriggerDown := false
}

; ===== Right-click lock (arm on F1, lock after RMB hold & release) =====
HoldMacroRmb() {
    global macroHoldingRmb
    if (!macroHoldingRmb) {
        macroHoldingRmb := true
        Send "{Blind}{RButton down}"
        UpdateHud()
    }
}

ReleaseMacroRmb() {
    global macroHoldingRmb
    if (macroHoldingRmb) {
        macroHoldingRmb := false
        Send "{Blind}{RButton up}"
        UpdateHud()
    }
}

SetLock(state) {
    global lockActive, userHolding
    if (lockActive = state)
        return

    lockActive := state
    if (lockActive) {
        ; Do NOT hold RMB yet; wait for user to hold & release RMB
        if (GetKeyState("RButton", "P"))
            userHolding := true
    } else {
        ReleaseMacroRmb()
    }
    UpdateHud()
}

OnPhysicalRButtonDown() {
    global userHolding
    if (!userHolding) {
        userHolding := true
        ReleaseMacroRmb()
    }
}

OnPhysicalRButtonUp() {
    global userHolding, lockActive, robloxActive
    if (userHolding) {
        userHolding := false
        if (lockActive && robloxActive)
            HoldMacroRmb()
    }
}

; ===== Mouse Back (XButton1) toggle spam R (5ms down / 5ms up = 10ms cycle) =====
SpamRTick() {
    global rSpamming, robloxActive, rSentDown
    if (!rSpamming || !robloxActive
        || GetKeyState("Alt", "P") || GetKeyState("LWin", "P") || GetKeyState("RWin", "P")) {
        StopSpamR()
        return
    }

    if (!rSentDown) {
        Send "{Blind}{r down}"
        rSentDown := true
    } else {
        Send "{Blind}{r up}"
        rSentDown := false
    }
}

StopSpamR() {
    global rSpamming, rSentDown
    wasSpamming := rSpamming
    rSpamming := false
    SetTimer(SpamRTick, 0)
    if (rSentDown) {
        Send "{Blind}{r up}"
        rSentDown := false
    }
    if (wasSpamming)
        UpdateHud()
}

; ===== Mouse Forward (XButton2) one-shot Blox Fruits combo =====
ComboTick() {
    global comboRunning, robloxActive, comboStep, comboKeyDown, comboActiveKey
    global comboSequence, comboHoldsMs, comboGapsMs

    while (comboRunning) {
        if (!robloxActive
            || GetKeyState("Alt", "P") || GetKeyState("LWin", "P") || GetKeyState("RWin", "P")) {
            StopCombo()
            return
        }

        if (!comboKeyDown) {
            comboActiveKey := comboSequence[comboStep]
            holdMs := comboHoldsMs[comboStep]
            Send "{Blind}{" comboActiveKey " down}"
            comboKeyDown := true
            if (holdMs > 0) {
                SetTimer(ComboTick, -holdMs)
                return
            }
        } else {
            Send "{Blind}{" comboActiveKey " up}"
            comboKeyDown := false
            comboActiveKey := ""
            if (comboStep >= comboSequence.Length) {
                StopCombo()
                return
            }
            delayMs := comboGapsMs[comboStep]
            comboStep += 1
            if (delayMs > 0) {
                SetTimer(ComboTick, -delayMs)
                return
            }
        }
    }
}

StopCombo() {
    global comboRunning, comboStep, comboKeyDown, comboActiveKey
    wasRunning := comboRunning
    comboRunning := false
    comboStep := 0
    SetTimer(ComboTick, 0)
    if (comboKeyDown && comboActiveKey != "") {
        Send "{Blind}{" comboActiveKey " up}"
    }
    comboKeyDown := false
    comboActiveKey := ""
    if (wasRunning)
        UpdateHud()
}

; ===== HUD & Cleanup =====
UpdateHud() {
    global lockActive, macroHoldingRmb, rSpamming, comboRunning, txtLock, txtSpam, txtCombo

    if (!lockActive) {
        txtLock.Value := "● OFF"
        txtLock.Opt("c6B7280")
    } else if (macroHoldingRmb) {
        txtLock.Value := "● LOCK"
        txtLock.Opt("c34D399")
    } else {
        txtLock.Value := "● WAIT"
        txtLock.Opt("cFBBF24")
    }

    if (rSpamming) {
        txtSpam.Value := "● SPAM"
        txtSpam.Opt("c34D399")
    } else {
        txtSpam.Value := "● OFF"
        txtSpam.Opt("c6B7280")
    }

    if (comboRunning) {
        txtCombo.Value := "● RUN"
        txtCombo.Opt("c34D399")
    } else {
        txtCombo.Value := "● OFF"
        txtCombo.Opt("c6B7280")
    }
}

Cleanup(*) {
    global winEventHook, winEventCb
    ReleaseMacroRmb()
    StopSpamR()
    StopCombo()
    if (winEventHook)
        DllCall("UnhookWinEvent", "Ptr", winEventHook)
    if (winEventCb)
        CallbackFree(winEventCb)
}
