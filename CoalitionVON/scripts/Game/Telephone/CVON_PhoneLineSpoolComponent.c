class CVON_PhoneLineSpoolComponentClass: SCR_GadgetComponentClass
{
}

//Phone line spool (CVON_TelephoneNetworkComponent). Laying needs it in hand. Its gadget key picks up a
//dropped line's end, repairs a cut or, while laying, shows how much wire is laid and left.
//==========================================================================================================================================================================
class CVON_PhoneLineSpoolComponent: SCR_GadgetComponent
{
	//------------------------------------------------------------------------------------------------
	override EGadgetType GetType()
	{
		return EGadgetType.SPECIALIST_ITEM;
	}

	//------------------------------------------------------------------------------------------------
	override protected void ModeSwitch(EGadgetMode mode, IEntity charOwner)
	{
		super.ModeSwitch(mode, charOwner);

		if (mode != EGadgetMode.IN_HAND || !charOwner || charOwner != SCR_PlayerController.GetLocalControlledEntity())
			return;

		if (!CVON_TelephoneNetworkComponent.GetInstance())
			return;

		SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate("#CVON-Hint_SpoolUsage"), WidgetManager.Translate("#CVON-Item_PhoneLineSpool_Name"), 8);
	}

	//------------------------------------------------------------------------------------------------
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
			if (network.GetCarriedLine(controller.GetPlayerId()))
			{
				controller.CVON_PhoneLineStatus();
				return;
			}

			SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate("#CVON-Hint_NoLineInReach"), WidgetManager.Translate("#CVON-Item_PhoneLineSpool_Name"), 3);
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
