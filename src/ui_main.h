#pragma once
#include <windows.h>

#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "app_settings.h"
#include "i18n.h"
#include "label_doc.h"
#include "label_layout.h"
#include "presets.h"
#include "print_config.h"
#include "printer.h"

class MainWindow {
public:
    explicit MainWindow(AppSettings settings);
    ~MainWindow();

    bool Create(HINSTANCE instance, int nCmdShow);
    int Run();
    HWND hwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK CanvasProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool RegisterClasses();
    void CreateMenus();
    void RebuildMenus();
    void ApplyLanguageToUi();
    void OnLanguageCommand(int id);
    void SetStatusHint(const char* key,
                       std::vector<std::wstring> args = {});
    void CreateFonts();
    void CreateControls();
    void CreatePropertyControls();
    void ShowTextControls(bool show);
    void ShowEanControls(bool show);
    void ShowDeleteButton(bool show);
    void UpdateEanInfo();
    void UpdateEanGeometryFields();
    void Layout();
    void LayoutProperties();
    void UpdateStatus();
    void OnPaintCanvas(HWND hwnd);
    void NewDocument();
    void OpenDocument();
    bool SaveDocument();
    bool SaveDocumentAs();
    void SaveDefaultTemplate();
    void LoadInitialDocument();
    bool ConfirmDiscardChanges();
    void OnAbout();
    void LoadPresets();
    void OpenLabelSizeDialog();
    void LoadPrintConfig();
    void SavePrintConfig();
    void OpenPrintSettingsDialog();
    void ValidateSavedPrinter();
    bool EnsurePrinterSelected();
    bool ValidateDocumentForPrint(std::wstring* error);
    bool HasEan13Warnings() const;
    void PrintCurrentDocument();
    void StartPrintJob(PrintRequest request);
    void OnPrintProgress(int current, int total);
    void OnPrintDone();
    void CancelPrintJob();
    void SetPrintingUi(bool printing);
    bool CreatePrintProgressWindow();
    void ShowPrintSetupError(const std::wstring& error);
    static LRESULT CALLBACK ProgressProc(HWND hwnd, UINT msg, WPARAM wParam,
                                         LPARAM lParam);
    LRESULT HandleProgressMessage(HWND hwnd, UINT msg, WPARAM wParam,
                                  LPARAM lParam);
    void OnLabelSizeApplied(int clampedElements);

    void AddTextElement();
    void AddEan13Element();
    void DeleteSelectedElement();
    Element* SelectedElement();
    const Element* SelectedElement() const;
    void SelectElementAt(int xPx, int yPx);
    void BeginDrag(int xPx, int yPx);
    void UpdateDrag(int xPx, int yPx);
    void EndDrag();
    void CancelDrag();
    void UpdatePropertyPanel();
    void UpdatePositionFields();
    void MarkDirty();
    void UpdateTitle();

    void OnCanvasLeftDown(int xPx, int yPx);
    void OnCanvasMouseMove(int xPx, int yPx);
    void OnCanvasLeftUp();
    void OnCanvasKeyDown(WPARAM key);
    void OnCanvasCaptureChanged();
    void OnCanvasMouseWheel(int wheelDelta, bool control);
    void BeginPan(int xPx, int yPx);
    void UpdatePan(int xPx, int yPx);
    void EndPan();
    void ZoomBy(double factor);
    void ResetViewToFit();

    SIZE MinTrackSize() const;
    SIZE WindowSizeForClient(int clientWidth, int clientHeight) const;
    CanvasViewport ComputeCanvasViewport();
    int Scale(int value) const { return MulDiv(value, dpi_, 96); }

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND canvas_ = nullptr;
    HWND status_ = nullptr;
    HWND panelTitle_ = nullptr;
    HWND panelHint_ = nullptr;
    HWND btnNew_ = nullptr;
    HWND btnOpen_ = nullptr;
    HWND btnSave_ = nullptr;
    HWND btnAddText_ = nullptr;
    HWND btnAddBarcode_ = nullptr;
    HWND btnDelete_ = nullptr;
    HWND btnLabelSize_ = nullptr;
    HWND btnPrint_ = nullptr;
    HWND btnZoomIn_ = nullptr;
    HWND btnZoomOut_ = nullptr;
    HWND contentLabel_ = nullptr;
    HWND contentEdit_ = nullptr;
    HWND fontLabel_ = nullptr;
    HWND fontCombo_ = nullptr;
    HWND sizeLabel_ = nullptr;
    HWND sizeCombo_ = nullptr;
    HWND underlineCheck_ = nullptr;
    HWND alignLabel_ = nullptr;
    HWND alignCombo_ = nullptr;
    HWND xLabel_ = nullptr;
    HWND xEdit_ = nullptr;
    HWND yLabel_ = nullptr;
    HWND yEdit_ = nullptr;
    HWND widthLabel_ = nullptr;
    HWND widthEdit_ = nullptr;
    HWND eanDigitsLabel_ = nullptr;
    HWND eanDigitsEdit_ = nullptr;
    HWND eanWidthLabel_ = nullptr;
    HWND eanWidthEdit_ = nullptr;
    HWND eanHeightLabel_ = nullptr;
    HWND eanHeightEdit_ = nullptr;
    HWND eanXLabel_ = nullptr;
    HWND eanXEdit_ = nullptr;
    HWND eanYLabel_ = nullptr;
    HWND eanYEdit_ = nullptr;
    HWND eanInfoLabel_ = nullptr;
    HWND deleteButton_ = nullptr;
    HMENU menu_ = nullptr;
    HMENU languageMenu_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT smallFont_ = nullptr;
    int dpi_ = 96;
    LabelDoc doc_;
    PresetList presets_;
    std::wstring presetsPath_;
    PrintConfig printConfig_;
    std::wstring configPath_;
    AppSettings settings_;
    std::vector<LanguageInfo> languages_;
    std::string statusHintKey_;
    std::vector<std::wstring> statusHintArgs_;
    bool printerConfirmed_ = true;
    std::thread printThread_;
    std::mutex printResultMutex_;
    PrintResult printResult_ = PrintResult::Failed;
    std::wstring printResultError_;
    HANDLE printCancelEvent_ = nullptr;
    HWND printProgress_ = nullptr;
    HWND printProgressLabel_ = nullptr;
    HWND printCancelButton_ = nullptr;
    bool printing_ = false;
    bool printCancelling_ = false;
    int printCopies_ = 0;
    std::wstring uiFontFace_;
    std::vector<std::wstring> fontFaces_;
    int selectedId_ = -1;
    bool updatingProperties_ = false;
    bool dragging_ = false;
    bool dragMoved_ = false;
    bool dirtyBeforeDrag_ = false;
    double dragStartMouseXMm_ = 0.0;
    double dragStartMouseYMm_ = 0.0;
    double dragStartElementX_ = 0.0;
    double dragStartElementY_ = 0.0;
    COLORREF eanInfoColor_ = RGB(60, 60, 60);
    bool manualZoom_ = false;
    double zoom_ = 1.0;
    int panX_ = 0;
    int panY_ = 0;
    bool panning_ = false;
    POINT panStart_{};
};
