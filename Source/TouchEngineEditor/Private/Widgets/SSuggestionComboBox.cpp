/* Shared Use License: This file is owned by Derivative Inc. (Derivative)
* and can only be used, and/or modified for use, in conjunction with
* Derivative's TouchDesigner software, and only if you are a licensee who has
* accepted Derivative's TouchDesigner license or assignment agreement
* (which also govern the use of this file). You may share or redistribute
* a modified version of this file provided the following conditions are met:
*
* 1. The shared file or redistribution must retain the information set out
* above and this list of conditions.
* 2. Derivative's name (Derivative Inc.) or its trademarks may not be used
* to endorse or promote products derived from this file without specific
* prior written permission from Derivative.
*/

#include "SSuggestionComboBox.h"
#include "Layout/WidgetPath.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/Views/SListView.h"


void SSuggestionComboBox::Construct(const FArguments& InArgs)
{
	OnTextChanged = InArgs._OnTextChanged;
	OnTextCommitted = InArgs._OnTextCommitted;
	OnGenerateWidget = InArgs._OnGenerateWidget;
	OnMenuOpenChanged = InArgs._OnMenuOpenChanged;
	BoundText = InArgs._Text;

	FocusChangingHandle = FSlateApplication::Get().OnFocusChanging().AddSP(this, &SSuggestionComboBox::OnGlobalFocusChanging);

	SOpenableComboBox::Construct(SOpenableComboBox::FArguments()
		.Content()
		[
			SAssignNew(TextBox, SEditableTextBox)
			.ClearKeyboardFocusOnCommit(false)
			.IsCaretMovedWhenGainFocus(true)
			.RevertTextOnEscape(false)
			.SelectAllTextOnCommit(false)
			.SelectAllTextWhenFocused(false)
			.Text(InArgs._Text)
			.OnKeyDownHandler(this, &SSuggestionComboBox::OnKeyDown)
			.OnTextChanged(this, &SSuggestionComboBox::HandleTextBoxTextChanged)
			.OnTextCommitted(this, &SSuggestionComboBox::HandleTextBoxTextCommitted)
		]
		.ContentPadding(FMargin(0))
		.OptionsSource(InArgs._OptionsSource)
		.OnGenerateWidget(this, &SSuggestionComboBox::HandleOnGenerateWidget)
		.OnSelectionCommitted_Lambda([this](TSharedPtr<FString> ProposedSelection, ESelectInfo::Type SelectInfo)
		{
			if (!IgnoreUIUpdate && ProposedSelection)
			{
				TextBox->SetText(FText::FromString(*ProposedSelection));
				HandleTextBoxTextCommitted(TextBox->GetText(), ETextCommit::OnEnter);
			}
		})
		.OnMenuOpenChanged(this, &SSuggestionComboBox::HandleOnMenuOpenChanged)
	);
}

SSuggestionComboBox::~SSuggestionComboBox()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnFocusChanging().Remove(FocusChangingHandle);
	}
}

void SSuggestionComboBox::SetText(const TAttribute<FText>& InNewText)
{
	const TGuardValue<bool> Guard(IgnoreUIUpdate, true);
	TextBox->SetText(InNewText);
}

void SSuggestionComboBox::FocusTextBox() const
{
	FWidgetPath TextBoxPath;

	FSlateApplication::Get().GeneratePathToWidgetUnchecked(TextBox.ToSharedRef(), TextBoxPath);
	FSlateApplication::Get().SetKeyboardFocus(TextBoxPath, EFocusCause::SetDirectly);
}

FReply SSuggestionComboBox::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	const FString& InputTextStr = TextBox->GetText().ToString();

	if (KeyEvent.GetKey() == EKeys::Enter)
	{
		HandleTextBoxTextCommitted(TextBox->GetText(), ETextCommit::OnEnter);
		return FReply::Handled();
	}
	if (KeyEvent.GetKey() == EKeys::Up)
	{
		if(!IsOpen())
		{
			RefreshOptions(TextBox->GetText());
			SetIsOpen(false, false);
		}
		
		return FReply::Handled();
	}
	else if(KeyEvent.GetKey() == EKeys::Down)
	{
		if(!IsOpen())
		{
			RefreshOptions(TextBox->GetText());
			SetIsOpen(false, false);
		}
	
		return FReply::Handled();
	}

	return SOpenableComboBox::OnKeyDown(MyGeometry, KeyEvent);
}

void SSuggestionComboBox::HandleTextBoxTextChanged(const FText& InText)
{
	// While the user types, the typed text replaces the bound one: TextBox->GetText returns the bound text otherwise.
	// HandleTextBoxTextCommitted binds it again. The text also changes here when the bound value does, after an undo for example.
	if (!IgnoreUIUpdate && TextBox->HasKeyboardFocus())
	{
		SetText(InText);
	}
	OnTextChanged.ExecuteIfBound(InText);
	RefreshOptions(InText);
}

void SSuggestionComboBox::HandleTextBoxTextCommitted(const FText& InText, ETextCommit::Type CommitInfo)
{
	OnTextCommitted.ExecuteIfBound(InText, CommitInfo);
	if (BoundText.IsBound())
	{
		SetText(BoundText); // Shows the committed value, and follows its later changes
	}
	if (!IgnoreUIUpdate)
	{
		IgnoreUIUpdate = true;
		RefreshOptions();
		this->SetIsOpen(false, false);
		
		if (TextBox->HasKeyboardFocus())
		{
			TextBox->SelectAllText();
		}
		else
		{
			TextBox->ClearSelection();
		}
		IgnoreUIUpdate = false;
	}
}

void SSuggestionComboBox::OnGlobalFocusChanging(const FFocusEvent& FocusEvent, const FWeakWidgetPath& OldFocusedWidgetPath, const TSharedPtr<SWidget>& OldFocusedWidget, const FWidgetPath& NewFocusedWidgetPath, const TSharedPtr<SWidget>& NewFocusedWidget)
{
	if (TextBox.IsValid() && NewFocusedWidgetPath.ContainsWidget(TextBox.Get())) // if we have the textbox focused
	{
		if (!IgnoreUIUpdate)
		{
			IgnoreUIUpdate = true;
			RefreshOptions();
			this->SetIsOpen(true, false);
			IgnoreUIUpdate = false;
		}
	}
	else if (TextBox.IsValid() && OldFocusedWidgetPath.ContainsWidget(TextBox.Get()) && FocusEvent.GetCause() == EFocusCause::Mouse)
	{
		// The text box lost focus to a click somewhere else
		TextBox->ClearSelection();
	}

}

TSharedRef<SWidget> SSuggestionComboBox::HandleOnGenerateWidget(TSharedPtr<FString> String)
{
	if (OnGenerateWidget.IsBound())
	{
		return OnGenerateWidget.Execute(String, SharedThis(this).ToSharedPtr());
	}
	return SNew(STextBlock).Text(NSLOCTEXT("SlateCore", "ComboBoxMissingOnGenerateWidgetMethod", "Please provide a .OnGenerateWidget() handler."));
}

void SSuggestionComboBox::HandleOnMenuOpenChanged(bool bOpen)
{
	ClearSelection();
	OnMenuOpenChanged.ExecuteIfBound(bOpen);
}

FReply SSuggestionComboBox::OnButtonClicked()
{
	RefreshOptions();
	FReply Reply = SOpenableComboBox::OnButtonClicked();

	return Reply;
}
