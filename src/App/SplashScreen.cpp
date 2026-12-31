#include "SplashScreen.h"
#include "Win32ResourceIds.h"

#include <Windows.h>
#include <Shlwapi.h>
#include <gdiplus.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <iterator>

namespace NeneEngine
{
	namespace
	{
		using Stage = SplashScreen::Stage;
		std::atomic<Stage> currentStage{Stage::Startup};

		HBITMAP DrawFrame(Gdiplus::Bitmap& image, int width, int height, Stage stage)
		{
			using namespace Gdiplus;
			constexpr const wchar_t* labels[] = {L"Starting engine", L"Loading scene", L"Initializing graphics",
			                                    L"Loading assets", L"Preparing shaders", L"Starting editor",
			                                    L"Rendering first frame"};
			static_assert(std::size(labels) == static_cast<int>(Stage::Finished));
			const int index = static_cast<int>(stage);
			Bitmap frame(width, height, PixelFormat24bppRGB);
			{
				Graphics graphics(&frame);
				graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
				graphics.DrawImage(&image, 0, 0, width, height);
				// Layout in design pixels, aligned to the left edge of the wordmark.
				const float scale = static_cast<float>(width) / 800.0f;
				graphics.ScaleTransform(scale, scale);
				graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
				Font version(L"Segoe UI", 18.0f, FontStyleBold, UnitPixel);
				Font caption(L"Segoe UI", 14.0f, FontStyleRegular, UnitPixel);
				SolidBrush accent(Color(190, 160, 255));
				SolidBrush muted(Color(196, 182, 203));
				SolidBrush track(Color(67, 55, 77));
				graphics.DrawString(L"v" NENEENGINE_VERSION, -1, &version, PointF(62, 268), &accent);
				graphics.DrawString(labels[index], -1, &caption, PointF(62, 360), &muted);
				graphics.FillRectangle(&track, 64, 388, 410, 4);
				graphics.FillRectangle(&accent, 64, 388, 410 * (index + 1) / static_cast<int>(Stage::Finished), 4);
			}
			HBITMAP bitmap = nullptr;
			frame.GetHBITMAP(Color(0, 0, 0), &bitmap);
			return bitmap;
		}

		void ShowSplash(std::stop_token stop)
		{
			const auto module = GetModuleHandleW(nullptr);
			const auto resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_SPLASH), MAKEINTRESOURCEW(10));
			if (!resource) return;
			const auto data = static_cast<const BYTE*>(LockResource(LoadResource(module, resource)));
			if (!data) return;
			Microsoft::WRL::ComPtr<IStream> stream;
			stream.Attach(SHCreateMemStream(data, SizeofResource(module, resource)));
			if (!stream) return;
			Gdiplus::Bitmap image(stream.Get());
			if (image.GetLastStatus() != Gdiplus::Ok) return;

			RECT area{};
			if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0)) return;
			const int width = (std::min)({MulDiv(800, GetDpiForSystem(), 96), int(area.right - area.left),
			                              int(area.bottom - area.top) * 16 / 9});
			const int height = width * 9 / 16;
			const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST,
			    L"STATIC", nullptr, WS_POPUP | SS_BITMAP | SS_REALSIZECONTROL,
			    (area.left + area.right - width) / 2, (area.top + area.bottom - height) / 2,
			    width, height, nullptr, nullptr, module, nullptr);
			if (!window) return;

			Stage displayed = Stage::Finished;
			while (!stop.stop_requested())
			{
				const Stage stage = currentStage.load();
				if (stage == Stage::Finished) break;
				if (stage != displayed)
				{
					const auto bitmap = DrawFrame(image, width, height, stage);
					if (!bitmap) break;
					const auto previous = SendMessageW(window, STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(bitmap));
					if (previous) DeleteObject(reinterpret_cast<HBITMAP>(previous));
					if (displayed == Stage::Finished) ShowWindow(window, SW_SHOWNOACTIVATE);
					UpdateWindow(window);
					displayed = stage;
				}
				MsgWaitForMultipleObjects(0, nullptr, FALSE, 16, QS_ALLINPUT);
				MSG message{};
				while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
				{
					if (message.message != WM_CLOSE) DispatchMessageW(&message);
				}
			}
			const auto last = SendMessageW(window, STM_SETIMAGE, IMAGE_BITMAP, 0);
			DestroyWindow(window);
			if (last) DeleteObject(reinterpret_cast<HBITMAP>(last));
		}
	} // namespace

	SplashScreen::SplashScreen(bool enabled)
	{
		if (!enabled) return;
		SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
		SetStage(Stage::Startup);
		m_thread = std::jthread([](std::stop_token stop)
		{
			Gdiplus::GdiplusStartupInput input;
			ULONG_PTR token{};
			if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) return;
			ShowSplash(stop);
			Gdiplus::GdiplusShutdown(token);
		});
	}

	SplashScreen::~SplashScreen() = default;

	void SplashScreen::SetStage(Stage stage)
	{
		currentStage.store(stage);
	}

	void SplashScreen::Close()
	{
		SetStage(Stage::Finished);
	}
} // namespace NeneEngine
