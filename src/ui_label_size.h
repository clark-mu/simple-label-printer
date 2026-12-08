#pragma once
#include <windows.h>

#include <functional>
#include <string>

#include "label_doc.h"
#include "presets.h"

class LabelSizeDialog {
public:
    LabelSizeDialog(LabelDoc* doc, PresetList* presets, std::wstring presetsPath,
                    std::function<void(int)> onApplied);
    ~LabelSizeDialog();

    bool ShowModal(HWND owner);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateControls();
    void Layout();
    void FillPresetCombo();
    void OnPresetChanged();
    void OnApply();
    void OnSavePreset();
    void OnDeletePreset();
    void ShowError(const std::wstring& text, bool red);
    bool ReadSizeFields(double* widthMm, double* heightMm);
    std::wstring EditText(HWND edit) const;
    int Scale(int value) const { return MulDiv(value, dpi_, 96); }

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    LabelDoc* doc_ = nullptr;
    PresetList* presets_ = nullptr;
    std::wstring presetsPath_;
    std::function<void(int)> onApplied_;
    HFONT font_ = nullptr;
    int dpi_ = 96;
    bool errorRed_ = false;

    HWND widthEdit_ = nullptr;
    HWND heightEdit_ = nullptr;
    HWND presetCombo_ = nullptr;
    HWND applyButton_ = nullptr;
    HWND savePresetButton_ = nullptr;
    HWND deletePresetButton_ = nullptr;
    HWND closeButton_ = nullptr;
    HWND errorLabel_ = nullptr;
    HWND widthLabel_ = nullptr;
    HWND heightLabel_ = nullptr;
    HWND presetLabel_ = nullptr;
};
