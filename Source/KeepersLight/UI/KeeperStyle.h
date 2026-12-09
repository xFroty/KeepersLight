#pragma once

#include "CoreMinimal.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

/** The look shared by the HUD and the menus: two open fonts and a handful of colours. */
namespace KeeperStyle
{
	inline FSlateFontInfo Font(const TCHAR* File, float Size, int32 Spacing = 0)
	{
		// One face per file, built from the file on disk the first time it is asked for.
		static TMap<FString, TSharedPtr<const FCompositeFont>> Faces;
		TSharedPtr<const FCompositeFont>& Face = Faces.FindOrAdd(File);
		if (!Face)
		{
			const TSharedRef<FStandaloneCompositeFont> Made = MakeShared<FStandaloneCompositeFont>();
			Made->DefaultTypeface.AppendFont(TEXT("Regular"), FPaths::ProjectContentDir() / TEXT("KeepersLight/Fonts") / File,
				EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			Face = Made;
		}
		FSlateFontInfo Info(Face, Size);
		Info.LetterSpacing = Spacing;
		return Info;
	}

	inline FSlateFontInfo Title(float Size, int32 Spacing = 120) { return Font(TEXT("Cinzel.ttf"), Size, Spacing); }
	inline FSlateFontInfo Body(float Size) { return Font(TEXT("EBGaramond.ttf"), Size); }
	inline FSlateFontInfo Voice(float Size) { return Font(TEXT("EBGaramond-Italic.ttf"), Size); }

	inline const FSlateBrush* White() { return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")); }

	inline const FLinearColor Ivory(0.84f, 0.82f, 0.74f);
	inline const FLinearColor Dim(0.45f, 0.46f, 0.46f);
	inline const FLinearColor Amber(1.f, 0.55f, 0.13f);
	inline const FLinearColor Blood(0.75f, 0.04f, 0.02f);
	inline const FLinearColor Ink(0.003f, 0.004f, 0.006f);
}
