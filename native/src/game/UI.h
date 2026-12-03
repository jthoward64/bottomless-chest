// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace BC::UI
{
	enum class Mode
	{
		kLauncher,  // from a placed chest, or the spell with bSpellOpensFullWindow: everything
		kDeposit,   // from the spell: no withdrawals
	};

	// Creates the hidden Prisma view; call at kDataLoaded
	void Init();
	// a_from: the chest activated, if any; Pack up removes it
	void Open(Mode a_mode, RE::TESObjectREFR* a_from = nullptr);
	void Close();
	[[nodiscard]] bool IsOpen();

	// bCombatLock is on and the player is in combat
	[[nodiscard]] bool CombatBlocks();

	// Vanilla Yes/No message box
	void Confirm(const std::string& a_text, std::function<void(bool)> a_onAnswer);

	void InstallSinks();
}
