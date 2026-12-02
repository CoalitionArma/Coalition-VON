//A held set sits after the holder's own radios, so Open Active Radio would open one of theirs first
class CVON_StationChangeChannelAction: SCR_ScriptedUserAction
{
	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		CVON_StationaryRadioComponent station = CVON_StationaryRadioComponent.FindStation(GetOwner());
		if (station && station.CanOperate(pUserEntity))
			station.OpenMenu();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!CVON_VONGameModeComponent.GetInstance())
			return false;

		CVON_StationaryRadioComponent station = CVON_StationaryRadioComponent.FindStation(GetOwner());
		return station && station.CanOperate(user);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		outName = "#CVON-Action_StationChangeChannel";
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}
}

//Re-keying takes a set from its side, so only sets the mission maker marks offer it
class CVON_StationRekeyAction: SCR_ScriptedUserAction
{
	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		CVON_StationaryRadioComponent station = CVON_StationaryRadioComponent.FindStation(GetOwner());
		if (pc && station)
			pc.RekeyStation(station.GetRplId());
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!CVON_VONGameModeComponent.GetInstance())
			return false;

		CVON_StationaryRadioComponent station = CVON_StationaryRadioComponent.FindStation(GetOwner());
		return station && station.CanRekey(user);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		outName = "#CVON-Action_StationRekey";
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}
}
