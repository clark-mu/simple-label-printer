#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "print_config.h"
#include "printer.h"

class PrintSettingsDialog {
public:
    PrintSettingsDialog(PrintConfig initial, double labelWidthMm,
                        double labelHeightMm,
                        std::function<void(const PrintConfig&)> onAccepted);
    ~PrintSettingsDialog();

    bool ShowModal(HWND owner);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                    LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateControls();
    void Layout();
    void CenterOverOwner();
    void LoadPrinters();
    void LoadPaperForms(bool keepSelection);
    void FillPaperCombo(const PrintConfig& desired);
    void OnPrinterChanged();
    void OnPreferences();
    void OnTestPrint();
    void OnAccept();
    bool ReadConfig(PrintConfig* config, std::wstring* error) const;
    bool ReadPaperChoice(PaperMode* mode, std::wstring* form) const;
    bool SelectPrinter(const std::wstring& name);
    std::wstring SelectedPrinter() const;
    void ShowError(const std::wstring& text, bool red);
    void EnableBusy(bool busy);
    int Scale(int value) const { return MulDiv(value, dpi_, 96); }

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    HFONT font_ = nullptr;
    int dpi_ = 96;
    bool accepted_ = false;
    double labelWidthMm_ = 0.0;
    double labelHeightMm_ = 0.0;
    PrintConfig initial_;
    std::function<void(const PrintConfig&)> onAccepted_;
    std::vector<PrinterName> printers_;
    std::vector<PaperForm> forms_;

    HWND printerLabel_ = nullptr;
    HWND printerCombo_ = nullptr;
    HWND paperLabel_ = nullptr;
    HWND paperCombo_ = nullptr;
    HWND orientationLabel_ = nullptr;
    HWND orientationCombo_ = nullptr;
    HWND offsetLabel_ = nullptr;
    HWND offsetXEdit_ = nullptr;
    HWND offsetYEdit_ = nullptr;
    HWND offsetXUnit_ = nullptr;
    HWND offsetYUnit_ = nullptr;
    HWND copiesLabel_ = nullptr;
    HWND copiesEdit_ = nullptr;
    HWND preferencesButton_ = nullptr;
    HWND testButton_ = nullptr;
    HWND okButton_ = nullptr;
    HWND cancelButton_ = nullptr;
    HWND errorLabel_ = nullptr;
    bool errorRed_ = false;
    bool busy_ = false;
};
