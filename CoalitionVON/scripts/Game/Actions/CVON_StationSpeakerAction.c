//Switching the speaker never keys a set, so anyone standing at it may do so
class CVON_StationSpeakerAction: SCR_ScriptedUserAction
{
	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		CVON_StationaryRadioComponent station = CVON_StationaryRadioComponent.FindStation(GetOwner());
		if (!pc || !station)
			return;

		pc.ToggleVehicleSpeaker(station.GetRplId());
		station.ShowNoKeyHint();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!CVON_VONGameModeComponent.GetInstance())
			return false;

		CVON_StationaryRadioComponent station = CVON_StationaryRadioComponent.FindStation(GetOwner());
		return station && station.IsWithinReach(user, CVON_StationaryRadioComponent.SPEAKER_SWITCH_REACH);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		CVON_StationaryRadioComponent station = CVON_StationaryRadioComponent.FindStation(GetOwner());
		if (station && station.IsSpeakerOn())
			outName = "#CVON-Action_StationSpeakerOff";
		else
			outName = "#CVON-Action_StationSpeakerOn";
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}
}
