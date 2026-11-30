//Cutting phone lines: with an entrenching tool in hand, the gadget key (left mouse button) while standing
//on a working phone line cuts it there (CVON_TelephoneNetworkComponent). Anywhere else the key does what
//it always did.
modded class SCR_CampaignBuildingGadgetToolComponent
{
	//------------------------------------------------------------------------------------------------
	override protected void ActivateAction()
	{
		if (CVON_CutPhoneLine())
			return;

		super.ActivateAction();
	}

	//------------------------------------------------------------------------------------------------
	//True when there was a phone line to cut and the server has been asked to cut it
	protected bool CVON_CutPhoneLine()
	{
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		ChimeraCharacter character = GetCharacterOwner();
		if (!network || !character || character != SCR_PlayerController.GetLocalControlledEntity())
			return false;

		if (!CVON_TelephoneNetworkComponent.IsOnFootAndAlive(character))
			return false;

		int lineId, segment;
		if (!network.FindLineToCut(character.GetOrigin(), lineId, segment))
			return false;

		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!controller)
			return false;

		controller.CVON_PhoneLineRequest(lineId, segment, CVON_EPhoneLineRequest.CUT);
		return true;
	}
}
