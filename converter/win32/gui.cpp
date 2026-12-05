/* ScummVM-AGA Converter - prepares adventure games for ScummVM on the Amiga 1200
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Plain Win32 front end, no extra libraries: drop the game's ZIP, pick the
 * output folder and formats; the conversion runs in a worker thread.
 *
 * Two or more arguments run it from the command prompt:
 *   ScummVM-AGA-Converter.exe <game.zip|folder> <output folder> [--name NAME] [--no-lha] [--no-hdf] [--standalone] [--audio-22050] [--camd|--camd-mt32]
 * One argument (a file dropped on the .exe icon): the window opens with it.
 */

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/convert.h"
#include "../src/payload.h"
#include "resource.h"

namespace {

// ---------------------------------------------------------------- strings

std::string toUtf8(const std::wstring &w) {
	if (w.empty())
		return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
	std::string s((size_t)n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
	return s;
}

std::wstring fromUtf8(const std::string &s) {
	if (s.empty())
		return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
	std::wstring w((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
	return w;
}

std::wstring parentDir(const std::wstring &path) {
	const size_t p = path.find_last_of(L"\\/");
	return p == std::wstring::npos ? std::wstring() : path.substr(0, p);
}

// ---------------------------------------------------------------- window state

enum {
	IDC_DROP = 100, IDC_INPUT, IDC_BROWSE_IN, IDC_OUTPUT, IDC_BROWSE_OUT, IDC_NAME,
	IDC_LHA, IDC_HDF, IDC_STANDALONE, IDC_START, IDC_OPEN, IDC_PROGRESS, IDC_LOG, IDC_LBL_IN, IDC_LBL_OUT,
	IDC_LBL_NAME, IDC_LBL_FMT, IDC_STATUS, IDC_AUDIO22, IDC_LBL_AUDIO,
	IDC_CAMD, IDC_CAMD_MT32, IDC_LBL_MUSIC
};

enum {
	WM_APP_LOG = WM_APP + 1,	// lParam: std::wstring* (deleted by the window)
	WM_APP_PROGRESS,			// wParam: 0..1000, lParam: std::wstring* or null
	WM_APP_DONE					// wParam: 1 ok, 0 error; lParam: std::wstring* summary
};

HWND g_wnd, g_drop, g_input, g_output, g_name, g_lha, g_hdf, g_standalone, g_audio22, g_camd, g_camdMT32, g_start, g_open, g_progress, g_log, g_status;
HFONT g_font, g_bigFont;
HBRUSH g_dropBrush;
int g_dpi = 96;
HANDLE g_worker = nullptr;
std::atomic<bool> g_cancel(false);
std::wstring g_lastOutput;

int S(int v) {	// 96 dpi units to pixels
	return MulDiv(v, g_dpi, 96);
}

std::wstring getText(HWND h) {
	const int n = GetWindowTextLengthW(h);
	std::wstring s((size_t)n + 1, L'\0');
	GetWindowTextW(h, &s[0], n + 1);
	s.resize((size_t)n);
	return s;
}

void appendLog(const std::wstring &line) {
	const int len = GetWindowTextLengthW(g_log);
	SendMessageW(g_log, EM_SETSEL, len, len);
	std::wstring t = (len ? L"\r\n" : L"") + line;
	SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)t.c_str());
	SendMessageW(g_log, EM_SCROLLCARET, 0, 0);
}

void setInput(const std::wstring &path) {
	SetWindowTextW(g_input, path.c_str());
	if (getText(g_output).empty())
		SetWindowTextW(g_output, parentDir(path).c_str());
	SetWindowTextW(g_drop, (L"Chosen game:\n" + path.substr(path.find_last_of(L"\\/") + 1)).c_str());
}

void setRunning(bool running) {
	SetWindowTextW(g_start, running ? L"Cancel" : L"Convert");
	for (HWND h : { g_input, g_output, g_name, g_lha, g_hdf, g_standalone, g_audio22, g_camd })
		EnableWindow(h, !running);
	EnableWindow(g_camdMT32, !running && SendMessageW(g_camd, BM_GETCHECK, 0, 0) == BST_CHECKED);
	EnableWindow(GetDlgItem(g_wnd, IDC_BROWSE_IN), !running);
	EnableWindow(GetDlgItem(g_wnd, IDC_BROWSE_OUT), !running);
	DragAcceptFiles(g_wnd, !running);
}

// ---------------------------------------------------------------- worker

struct Job {
	conv::Options opt;
};

DWORD WINAPI worker(LPVOID param) {
	Job *job = (Job *)param;
	conv::Reporter rep;
	rep.log = [](const std::string &s) {
		PostMessageW(g_wnd, WM_APP_LOG, 0, (LPARAM) new std::wstring(fromUtf8(s)));
	};
	int lastPermille = -1;
	std::string lastWhat;
	rep.progress = [&](double f, const std::string &what) {
		const int p = (int)(f * 1000);
		if (p != lastPermille || what != lastWhat) {
			lastPermille = p;
			std::wstring *w = nullptr;
			if (what != lastWhat) {
				lastWhat = what;
				w = new std::wstring(fromUtf8(what));
			}
			PostMessageW(g_wnd, WM_APP_PROGRESS, (WPARAM)p, (LPARAM)w);
		}
	};
	rep.cancelled = []() { return g_cancel.load(); };
	std::wstring *summary;
	WPARAM ok = 0;
	try {
		const conv::Result r = conv::convertGame(job->opt, rep);
		std::wstring s = L"Done: " + fromUtf8(conv::latin1ToUtf8(r.gameName)) + L" (" + fromUtf8(r.executable) + L").";
		for (const std::string &w : r.warnings)
			PostMessageW(g_wnd, WM_APP_LOG, 0, (LPARAM) new std::wstring(L"WARNING: " + fromUtf8(w)));
		if (!r.lhaPath.empty())
			s += L"\r\n  " + fromUtf8(r.lhaPath) + L"\r\n    to unpack on the Amiga (needs ScummVM-AGA installed with " + fromUtf8(r.executable) +
				 L" and the Assign ScummVM: to its drawer)";
		if (!r.hdfPath.empty())
			s += L"\r\n  " + fromUtf8(r.hdfPath) + L"\r\n    hard disk for WinUAE / Amiga Forever, with ScummVM included: double-click \"Play\"";
		if (!r.standalonePath.empty())
			s += L"\r\n  " + fromUtf8(r.standalonePath) + L"\r\n    to unpack anywhere on the Amiga, with ScummVM included: nothing to install, double-click \"Play\"";
		summary = new std::wstring(s);
		ok = 1;
	} catch (const std::exception &e) {
		summary = new std::wstring(L"ERROR: " + fromUtf8(e.what()));
	}
	PostMessageW(g_wnd, WM_APP_DONE, ok, (LPARAM)summary);
	delete job;
	return 0;
}

void startOrCancel() {
	if (g_worker) {
		g_cancel = true;
		SetWindowTextW(g_status, L"Cancelling...");
		return;
	}
	const std::wstring in = getText(g_input), out = getText(g_output);
	if (in.empty()) {
		MessageBoxW(g_wnd, L"Drag the game's ZIP file into the window, or choose it with \"Browse...\".",
					L"ScummVM-AGA Converter", MB_ICONINFORMATION);
		return;
	}
	if (out.empty()) {
		MessageBoxW(g_wnd, L"Choose the folder where the files for the Amiga are saved.", L"ScummVM-AGA Converter", MB_ICONINFORMATION);
		return;
	}
	const bool lha = SendMessageW(g_lha, BM_GETCHECK, 0, 0) == BST_CHECKED;
	const bool hdf = SendMessageW(g_hdf, BM_GETCHECK, 0, 0) == BST_CHECKED;
	const bool standalone = SendMessageW(g_standalone, BM_GETCHECK, 0, 0) == BST_CHECKED;
	if (!lha && !hdf && !standalone) {
		MessageBoxW(g_wnd, L"Choose at least one format: LHA archive, HDF disk or standalone LHA archive.", L"ScummVM-AGA Converter", MB_ICONINFORMATION);
		return;
	}
	Job *job = new Job;
	job->opt.input = toUtf8(in);
	job->opt.outputDir = toUtf8(out);
	job->opt.gameName = toUtf8(getText(g_name));
	job->opt.makeLha = lha;
	job->opt.makeHdf = hdf;
	job->opt.makeStandalone = standalone;
	if (SendMessageW(g_audio22, BM_GETCHECK, 0, 0) == BST_CHECKED)
		job->opt.audioRate = 22050;
	job->opt.camd = SendMessageW(g_camd, BM_GETCHECK, 0, 0) == BST_CHECKED;
	job->opt.camdMT32 = job->opt.camd && SendMessageW(g_camdMT32, BM_GETCHECK, 0, 0) == BST_CHECKED;
	job->opt.payload = conv::payloadData();
	job->opt.payloadSize = conv::payloadSize();
	g_lastOutput = out;
	g_cancel = false;
	SetWindowTextW(g_log, L"");
	SendMessageW(g_progress, PBM_SETPOS, 0, 0);
	ShowWindow(g_open, SW_HIDE);
	setRunning(true);
	g_worker = CreateThread(nullptr, 0, worker, job, 0, nullptr);
	if (!g_worker) {
		delete job;
		setRunning(false);
		MessageBoxW(g_wnd, L"Cannot start the conversion.", L"ScummVM-AGA Converter", MB_ICONERROR);
	}
}

// ---------------------------------------------------------------- dialogs

void browseInput() {
	wchar_t file[MAX_PATH * 4] = L"";
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = g_wnd;
	ofn.lpstrFilter = L"ZIP archives (*.zip)\0*.zip\0All files (*.*)\0*.*\0";
	ofn.lpstrFile = file;
	ofn.nMaxFile = sizeof(file) / sizeof(file[0]);
	ofn.lpstrTitle = L"The game's ZIP file";
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
	if (GetOpenFileNameW(&ofn))
		setInput(file);
}

bool pickFolder(std::wstring &result, const wchar_t *title) {
	IFileOpenDialog *dlg = nullptr;
	bool ok = false;
	if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, (void **)&dlg))) {
		DWORD opts = 0;
		dlg->GetOptions(&opts);
		dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
		dlg->SetTitle(title);
		if (SUCCEEDED(dlg->Show(g_wnd))) {
			IShellItem *item = nullptr;
			if (SUCCEEDED(dlg->GetResult(&item))) {
				PWSTR path = nullptr;
				if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
					result = path;
					CoTaskMemFree(path);
					ok = true;
				}
				item->Release();
			}
		}
		dlg->Release();
		return ok;
	}
	// no IFileOpenDialog (before Vista): SHBrowseForFolder
	BROWSEINFOW bi = {};
	bi.hwndOwner = g_wnd;
	bi.lpszTitle = title;
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
	if (pidl) {
		wchar_t path[MAX_PATH];
		if (SHGetPathFromIDListW(pidl, path)) {
			result = path;
			ok = true;
		}
		CoTaskMemFree(pidl);
	}
	return ok;
}

// ---------------------------------------------------------------- layout

HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, DWORD exStyle = 0) {
	HWND h = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g_wnd,
							 (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
	SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
	return h;
}

void layout() {
	RECT rc;
	GetClientRect(g_wnd, &rc);
	const int m = S(12), w = rc.right - 2 * m, lh = S(23), bw = S(96), gap = S(6);
	int y = m;
	MoveWindow(g_drop, m, y, w, S(70), TRUE);
	y += S(70) + S(10);
	const int lw = S(118);
	auto row = [&](int lblId, HWND edit, int btnId) {
		MoveWindow(GetDlgItem(g_wnd, lblId), m, y + S(3), lw, lh, TRUE);
		const int ew = w - lw - (btnId ? bw + gap : 0);
		MoveWindow(edit, m + lw, y, ew, lh, TRUE);
		if (btnId)
			MoveWindow(GetDlgItem(g_wnd, btnId), m + lw + ew + gap, y - 1, bw, lh + 2, TRUE);
		y += lh + gap;
	};
	row(IDC_LBL_IN, g_input, IDC_BROWSE_IN);
	row(IDC_LBL_OUT, g_output, IDC_BROWSE_OUT);
	row(IDC_LBL_NAME, g_name, 0);
	MoveWindow(GetDlgItem(g_wnd, IDC_LBL_FMT), m, y + S(3), lw, lh, TRUE);
	MoveWindow(g_lha, m + lw, y, w - lw, lh, TRUE);
	y += lh;
	MoveWindow(g_hdf, m + lw, y, w - lw, lh, TRUE);
	y += lh;
	MoveWindow(g_standalone, m + lw, y, w - lw, lh, TRUE);
	y += lh + S(6);
	MoveWindow(GetDlgItem(g_wnd, IDC_LBL_AUDIO), m, y + S(3), lw, lh, TRUE);
	MoveWindow(g_audio22, m + lw, y, w - lw, lh, TRUE);
	y += lh + S(6);
	MoveWindow(GetDlgItem(g_wnd, IDC_LBL_MUSIC), m, y + S(3), lw, lh, TRUE);
	MoveWindow(g_camd, m + lw, y, w - lw, lh, TRUE);
	y += lh;
	MoveWindow(g_camdMT32, m + lw, y, w - lw, lh, TRUE);
	y += lh + S(10);
	MoveWindow(g_start, m, y, S(120), S(30), TRUE);
	MoveWindow(g_open, m + S(120) + gap, y, S(150), S(30), TRUE);
	MoveWindow(g_status, m + S(280), y + S(7), w - S(280), lh, TRUE);
	y += S(30) + S(8);
	MoveWindow(g_progress, m, y, w, S(16), TRUE);
	y += S(16) + S(8);
	MoveWindow(g_log, m, y, w, rc.bottom - y - m > 0 ? rc.bottom - y - m : 0, TRUE);
}

void createControls() {
	NONCLIENTMETRICSW ncm = {};
	ncm.cbSize = sizeof(ncm);
	SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
	LOGFONTW lf = ncm.lfMessageFont;
	lf.lfHeight = -MulDiv(9, g_dpi, 72);
	g_font = CreateFontIndirectW(&lf);
	lf.lfHeight = -MulDiv(12, g_dpi, 72);
	lf.lfWeight = FW_SEMIBOLD;
	g_bigFont = CreateFontIndirectW(&lf);
	g_dropBrush = CreateSolidBrush(RGB(232, 240, 250));

	g_drop = make(L"STATIC", L"Drop the game's ZIP file here\n(with the game files, the audio and everything else)",
				  SS_CENTER | SS_CENTERIMAGE | SS_NOTIFY, IDC_DROP, WS_EX_CLIENTEDGE);
	SendMessageW(g_drop, WM_SETFONT, (WPARAM)g_bigFont, TRUE);
	make(L"STATIC", L"Game (ZIP):", 0, IDC_LBL_IN);
	g_input = make(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, IDC_INPUT);
	make(L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, IDC_BROWSE_IN);
	make(L"STATIC", L"Save to:", 0, IDC_LBL_OUT);
	g_output = make(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, IDC_OUTPUT);
	make(L"BUTTON", L"Folder...", BS_PUSHBUTTON | WS_TABSTOP, IDC_BROWSE_OUT);
	make(L"STATIC", L"Name (optional):", 0, IDC_LBL_NAME);
	g_name = make(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, IDC_NAME);
	SendMessageW(g_name, EM_SETCUEBANNER, TRUE, (LPARAM)L"from the ZIP file name");
	make(L"STATIC", L"Create:", 0, IDC_LBL_FMT);
	g_lha = make(L"BUTTON", L"LHA archive, to unpack on the Amiga 1200", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_LHA);
	g_hdf = make(L"BUTTON", L"HDF hard disk with ScummVM included (WinUAE, Amiga Forever)", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_HDF);
	g_standalone = make(L"BUTTON", L"LHA archive with ScummVM included (nothing to install on the Amiga)", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_STANDALONE);
	make(L"STATIC", L"Audio:", 0, IDC_LBL_AUDIO);
	// off by default: 11025 Hz is what a 68020 can afford
	g_audio22 = make(L"BUTTON", L"Audio 22050 Hz (68030 or better; 11025 Hz for the 68020)", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_AUDIO22);
	make(L"STATIC", L"Music:", 0, IDC_LBL_MUSIC);
	// off by default: needs camd.library and a MIDI interface on the Amiga
	g_camd = make(L"BUTTON", L"MIDI device through CAMD (needs camd.library and a MIDI interface)", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_CAMD);
	g_camdMT32 = make(L"BUTTON", L"Roland MT-32 or mt32-pi in MT-32 mode (off: General MIDI)", BS_AUTOCHECKBOX | WS_TABSTOP, IDC_CAMD_MT32);
	EnableWindow(g_camdMT32, FALSE);
	SendMessageW(g_lha, BM_SETCHECK, BST_CHECKED, 0);
	SendMessageW(g_hdf, BM_SETCHECK, BST_CHECKED, 0);
	g_start = make(L"BUTTON", L"Convert", BS_DEFPUSHBUTTON | WS_TABSTOP, IDC_START);
	g_open = make(L"BUTTON", L"Open the folder", BS_PUSHBUTTON | WS_TABSTOP, IDC_OPEN);
	ShowWindow(g_open, SW_HIDE);
	g_status = make(L"STATIC", L"", SS_LEFTNOWORDWRAP, IDC_STATUS);
	g_progress = make(PROGRESS_CLASSW, L"", 0, IDC_PROGRESS);
	SendMessageW(g_progress, PBM_SETRANGE32, 0, 1000);
	g_log = make(L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, IDC_LOG);
	SendMessageW(g_log, EM_SETLIMITTEXT, 4 * 1024 * 1024, 0);
	appendLog(L"ScummVM-AGA Converter: prepares adventure games (LucasArts, Sierra, Westwood, Revolution, Adventure Soft, "
			  L"Coktel, Delphine and others) for ScummVM on the Amiga 1200.");
	appendLog(L"1. Drag the ZIP with the game files into the window (Remastered editions and ScummVM Tools audio too).");
	appendLog(L"2. Choose where to save and the formats, then press \"Convert\".");
	appendLog(L"The program detects the game and picks the right ScummVM-AGA executable. The .ogg/.mp3/.flac audio tracks "
			  L"become WAV for Paula; games that cannot run (640x480, SCI32, ...) are reported.");
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
	switch (msg) {
	case WM_CREATE:
		g_wnd = hwnd;
		createControls();
		DragAcceptFiles(hwnd, TRUE);
		return 0;
	case WM_SIZE:
		layout();
		return 0;
	case DM_GETDEFID:	// Enter in a field (IsDialogMessage) presses "Convert"
		return MAKELRESULT(IDC_START, DC_HASDEFID);
	case WM_GETMINMAXINFO: {
		MINMAXINFO *mmi = (MINMAXINFO *)lp;
		mmi->ptMinTrackSize.x = S(560);
		mmi->ptMinTrackSize.y = S(582);
		// never more than the screen has, or the size chosen at the start
		// for a low screen would be raised again
		RECT work;
		if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
			if (mmi->ptMinTrackSize.x > work.right - work.left)
				mmi->ptMinTrackSize.x = work.right - work.left;
			if (mmi->ptMinTrackSize.y > work.bottom - work.top)
				mmi->ptMinTrackSize.y = work.bottom - work.top;
		}
		return 0;
	}
	case WM_CTLCOLORSTATIC:
		if ((HWND)lp == g_drop) {
			SetBkColor((HDC)wp, RGB(232, 240, 250));
			SetTextColor((HDC)wp, RGB(20, 60, 120));
			return (LRESULT)g_dropBrush;
		}
		break;
	case WM_DROPFILES: {
		HDROP drop = (HDROP)wp;
		wchar_t path[MAX_PATH * 4];
		if (DragQueryFileW(drop, 0, path, sizeof(path) / sizeof(path[0])))
			setInput(path);
		DragFinish(drop);
		return 0;
	}
	case WM_COMMAND:
		switch (LOWORD(wp)) {
		case IDC_BROWSE_IN:
			browseInput();
			return 0;
		case IDC_DROP:
			if (HIWORD(wp) == STN_CLICKED && !g_worker)
				browseInput();
			return 0;
		case IDC_BROWSE_OUT: {
			std::wstring dir;
			if (pickFolder(dir, L"Folder where the files for the Amiga are saved"))
				SetWindowTextW(g_output, dir.c_str());
			return 0;
		}
		case IDC_START:
			startOrCancel();
			return 0;
		case IDC_CAMD:
			// MT-32 or General MIDI only matters with CAMD on
			EnableWindow(g_camdMT32, SendMessageW(g_camd, BM_GETCHECK, 0, 0) == BST_CHECKED);
			return 0;
		case IDC_OPEN:
			ShellExecuteW(hwnd, L"open", g_lastOutput.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
			return 0;
		}
		break;
	case WM_APP_LOG: {
		std::wstring *s = (std::wstring *)lp;
		appendLog(*s);
		delete s;
		return 0;
	}
	case WM_APP_PROGRESS: {
		SendMessageW(g_progress, PBM_SETPOS, wp, 0);
		std::wstring *s = (std::wstring *)lp;
		if (s) {
			SetWindowTextW(g_status, s->c_str());
			delete s;
		}
		return 0;
	}
	case WM_APP_DONE: {
		std::wstring *s = (std::wstring *)lp;
		WaitForSingleObject(g_worker, INFINITE);
		CloseHandle(g_worker);
		g_worker = nullptr;
		setRunning(false);
		appendLog(*s);
		if (wp) {
			SendMessageW(g_progress, PBM_SETPOS, 1000, 0);
			SetWindowTextW(g_status, L"Conversion complete.");
			ShowWindow(g_open, SW_SHOW);
		} else {
			SendMessageW(g_progress, PBM_SETPOS, 0, 0);
			SetWindowTextW(g_status, g_cancel ? L"Conversion cancelled." : L"Conversion failed.");
			if (!g_cancel)
				MessageBoxW(hwnd, s->c_str(), L"ScummVM-AGA Converter", MB_ICONERROR);
		}
		delete s;
		return 0;
	}
	case WM_CLOSE:
		if (g_worker) {
			if (MessageBoxW(hwnd, L"A conversion is running: stop it?", L"ScummVM-AGA Converter",
							MB_YESNO | MB_ICONQUESTION) != IDYES)
				return 0;
			g_cancel = true;
			WaitForSingleObject(g_worker, 30000);
		}
		DestroyWindow(hwnd);
		return 0;
	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------- command line

void conPrint(const std::wstring &s) {
	HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
	DWORD written;
	if (h && h != INVALID_HANDLE_VALUE) {
		if (!WriteConsoleW(h, s.c_str(), (DWORD)s.size(), &written, nullptr)) {
			const std::string u = toUtf8(s);	// redirected, write UTF-8 bytes
			WriteFile(h, u.data(), (DWORD)u.size(), &written, nullptr);
		}
	}
}

int runCommandLine(int argc, wchar_t **argv) {
	AttachConsole(ATTACH_PARENT_PROCESS);
	conv::Options opt;
	std::vector<std::wstring> pos;
	for (int i = 1; i < argc; i++) {
		const std::wstring a = argv[i];
		if (a == L"--name" && i + 1 < argc)
			opt.gameName = toUtf8(argv[++i]);
		else if (a == L"--no-lha")
			opt.makeLha = false;
		else if (a == L"--no-hdf")
			opt.makeHdf = false;
		else if (a == L"--standalone")
			opt.makeStandalone = true;
		else if (a == L"--audio-22050")
			opt.audioRate = 22050;
		else if (a == L"--camd")
			opt.camd = true;
		else if (a == L"--camd-mt32")
			opt.camd = opt.camdMT32 = true;
		else
			pos.push_back(a);
	}
	if (pos.size() != 2) {
		conPrint(L"\r\nUsage: ScummVM-AGA-Converter.exe <game.zip|folder> <output folder> [--name NAME] [--no-lha] [--no-hdf] [--standalone] [--audio-22050] [--camd|--camd-mt32]\r\n");
		return 2;
	}
	opt.input = toUtf8(pos[0]);
	opt.outputDir = toUtf8(pos[1]);
	opt.payload = conv::payloadData();
	opt.payloadSize = conv::payloadSize();
	conv::Reporter rep;
	rep.log = [](const std::string &s) { conPrint(L"\r\n" + fromUtf8(s)); };
	conPrint(L"\r\n");
	try {
		const conv::Result r = conv::convertGame(opt, rep);
		for (const std::string &w : r.warnings)
			conPrint(L"\r\nWARNING: " + fromUtf8(w));
		conPrint(L"\r\nOK: " + fromUtf8(conv::latin1ToUtf8(r.gameName)) + L" (" + fromUtf8(r.executable) + L")\r\n");
		return 0;
	} catch (const std::exception &e) {
		conPrint(L"\r\nERROR: " + fromUtf8(e.what()) + L"\r\n");
		return 1;
	}
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
	int argc = 0;
	wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (argv && argc >= 3)
		return runCommandLine(argc, argv);

	SetProcessDPIAware();
	CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
	InitCommonControlsEx(&icc);
	HDC dc = GetDC(nullptr);
	g_dpi = GetDeviceCaps(dc, LOGPIXELSY);
	ReleaseDC(nullptr, dc);

	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = wndProc;
	wc.hInstance = inst;
	wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
	wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
								   GetSystemMetrics(SM_CYSMICON), 0);
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
	wc.lpszClassName = L"ScummVMAGAConverter";
	RegisterClassExW(&wc);
	// the window has to fit above the taskbar: at 150% on a 1080 line screen
	// it would be 1053 pixels high, so it goes to the top and gets shorter
	// (the log box takes what is left)
	int winX = CW_USEDEFAULT, winY = CW_USEDEFAULT, winW = S(720), winH = S(702);
	RECT work;
	if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0) &&
		(winH > work.bottom - work.top || winW > work.right - work.left)) {
		if (winH > work.bottom - work.top)
			winH = work.bottom - work.top;
		if (winW > work.right - work.left)
			winW = work.right - work.left;
		winX = work.left + (work.right - work.left - winW) / 2;
		winY = work.top;
	}
	HWND hwnd = CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, L"ScummVM-AGA Converter", WS_OVERLAPPEDWINDOW,
								winX, winY, winW, winH, nullptr, nullptr, inst, nullptr);
	if (argv && argc == 2)
		setInput(argv[1]);
	if (argv)
		LocalFree(argv);
	ShowWindow(hwnd, show);
	UpdateWindow(hwnd);

	MSG msg;
	while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
		if (!IsDialogMessageW(hwnd, &msg)) {
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	}
	CoUninitialize();
	return (int)msg.wParam;
}
