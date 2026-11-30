class CVON_PhoneLineSpoolComponentClass: SCR_GadgetComponentClass
{
}

//A spool of field wire. Held in the hand like an entrenching tool, it is what lays phone line
//(CVON_TelephoneNetworkComponent): "Lay Phone Line From Here" at a telephone needs it in hand, the line
//stops when it is put away, and it is used up when the line is connected or runs out.
//With it in hand, the gadget key (left mouse button) does the wire work on the ground: it picks up the
//end of a dropped line, or repairs a cut.
//==========================================================================================================================================================================
class CVON_PhoneLineSpoolComponent: SCR_GadgetComponent
{
	//------------------------------------------------------------------------------------------------
	override EGadgetType GetType()
	{
		return EGadgetType.SPECIALIST_ITEM;
	}

	//------------------------------------------------------------------------------------------------
	//Our own character took the spool in hand: say what it does
	override protected void ModeSwitch(EGadgetMode mode, IEntity charOwner)
	{
		super.ModeSwitch(mode, charOwner);

		if (mode != EGadgetMode.IN_HAND || !charOwner || charOwner != SCR_PlayerController.GetLocalControlledEntity())
			return;

		if (!CVON_TelephoneNetworkComponent.GetInstance())
			return;

		SCR_HintManagerComponent.ShowCustomHint("Use a telephone to lay a line from it. Left click by the end of a dropped line to pick it up, or by a cut to repair it.", "Phone Line Spool", 8);
	}

	//------------------------------------------------------------------------------------------------
	//The gadget key, on the machine of the player holding the spool
	override void ActivateAction()
	{
		ChimeraCharacter character = GetCharacterOwner();
		if (!character || character != SCR_PlayerController.GetLocalControlledEntity())
			return;

		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!network || !controller)
			return;

		int lineId, segment, request;
		if (!network.FindLineWork(character.GetOrigin(), controller.GetPlayerId(), lineId, segment, request))
		{
			SCR_HintManagerComponent.ShowCustomHint("No dropped or cut phone line within reach.", "Phone Line Spool", 3);
			return;
		}

		controller.CVON_PhoneLineRequest(lineId, segment, request);
	}
}

//On each local piece of wire: which line and segment it is, for CVON_PhoneLineSegmentAction
class CVON_PhoneLineSegmentComponentClass: ScriptComponentClass
{
}

class CVON_PhoneLineSegmentComponent: ScriptComponent
{
	protected int m_iLineId;
	protected int m_iSegment;

	void Setup(int lineId, int segment)
	{
		m_iLineId = lineId;
		m_iSegment = segment;
	}

	int GetLineId()
	{
		return m_iLineId;
	}

	int GetSegment()
	{
		return m_iSegment;
	}
}
