#include "AAGameWindows.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AAPlayerController.h"

// STUB (lead, spec 004): an empty window. The feature's agent replaces this file.
namespace
{
	class FAABuildMenuStub final : public FAAHudWindow
	{
	public:
		virtual FName GetId() const override { return TEXT("Build"); }
		virtual void Draw(FAAHudPainter& Painter, const FVector2D& /*Cursor*/) override
		{
			Painter.Box(660.0, 340.0, 600.0, 400.0, FAAHudPainter::Panel());
			Painter.Text(960.0, 360.0, FText::FromString(TEXT("Build")), 28.0, FAAHudPainter::Ink(), EAAAlign::Center, true);
		}
	};
}

TSharedRef<FAAHudWindow> AAGameWindows::MakeBuildMenu(AAAPlayerController& /*Player*/)
{
	return MakeShared<FAABuildMenuStub>();
}

void AAGameWindows::DrawToolLine(AAAPlayerController& /*Player*/, FAAHudPainter& /*Painter*/)
{
}
