//Shared by the telephone's actions
class CVON_TelephoneActionBase: SCR_ScriptedUserAction
{
	//------------------------------------------------------------------------------------------------
	protected CVON_TelephoneComponent GetPhone()
	{
		IEntity owner = GetOwner();
		if (!owner)
			return null;
		return CVON_TelephoneComponent.Cast(owner.FindComponent(CVON_TelephoneComponent));
	}

	//------------------------------------------------------------------------------------------------
	protected void Request(int request)
	{
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		CVON_TelephoneComponent phone = GetPhone();
		if (controller && phone)
			controller.CVON_PhoneRequest(phone.GetRplId(), request);
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}
}

//"Pick Up Receiver" / "Hang Up Receiver": while you hold it you talk with everyone holding a receiver on
//the telephones this one is connected to
class CVON_TelephoneHandsetAction: CVON_TelephoneActionBase
{
	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		Request(CVON_EPhoneRequest.HANDSET);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		CVON_TelephoneComponent phone = GetPhone();
		if (!phone || !CVON_TelephoneNetworkComponent.GetInstance())
			return false;

		if (phone.m_iHolderId == SCR_PlayerController.GetLocalPlayerId())
			return true;

		//Someone else is holding it
		if (phone.m_iHolderId != 0)
			return false;

		return phone.CanReach(user, CVON_TelephoneNetworkComponent.PHONE_REACH);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		CVON_TelephoneComponent phone = GetPhone();
		if (phone && phone.m_iHolderId != 0 && phone.m_iHolderId == SCR_PlayerController.GetLocalPlayerId())
			outName = "#CVON-Action_HangUpReceiver";
		else
			outName = "#CVON-Action_PickUpReceiver";
		return true;
	}
}

//"Lay Phone Line From Here" with a phone line spool held in your hand; then at another telephone "Connect Phone
//Line", or back at the first one "Reel Phone Line Back In"
class CVON_TelephoneLineAction: CVON_TelephoneActionBase
{
	//Looked up at most twice a second, not every frame the action is on screen
	protected bool m_bHasSpool;
	protected float m_fNextSpoolCheck;

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		Request(CVON_EPhoneRequest.LINE);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		CVON_TelephoneComponent phone = GetPhone();
		if (!phone || !CVON_TelephoneNetworkComponent.GetInstance())
			return false;

		return phone.CanReach(user, CVON_TelephoneNetworkComponent.PHONE_REACH);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (!network)
			return false;

		if (!network.m_bLineNeedsSpool)
			return true;

		float now = GetGame().GetWorld().GetWorldTime();
		if (now >= m_fNextSpoolCheck)
		{
			m_fNextSpoolCheck = now + 500;
			m_bHasSpool = network.HoldsSpool(user);
		}

		if (!m_bHasSpool)
			SetCannotPerformReason("#CVON-Reason_HoldSpool");
		return m_bHasSpool;
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		outName = "#CVON-Action_LayLine";

		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		CVON_TelephoneComponent phone = GetPhone();
		if (!network || !phone)
			return true;

		CVON_PhoneLine carried = network.GetCarriedLine(SCR_PlayerController.GetLocalPlayerId());
		if (!carried)
			return true;

		if (carried.m_PhoneA == phone.GetRplId())
			outName = "#CVON-Action_ReelIn";
		else
			outName = "#CVON-Action_ConnectLine";
		return true;
	}
}

//"Disconnect Phone Lines": rips out every line on this telephone
class CVON_TelephoneDisconnectAction: CVON_TelephoneActionBase
{
	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		Request(CVON_EPhoneRequest.DISCONNECT);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		CVON_TelephoneComponent phone = GetPhone();
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (!phone || !network || !network.HasLines(phone.GetRplId()))
			return false;

		return phone.CanReach(user, CVON_TelephoneNetworkComponent.PHONE_REACH);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		outName = "#CVON-Action_DisconnectLines";
		return true;
	}
}

//On each piece of wire. With an entrenching tool in hand: "Cut Phone Line" on a working line. With a
//phone line spool in hand: "Repair Phone Line" next to a cut, and "Pick Up Phone Line" at the end of a
//dropped line. The wire pieces are local to each machine, so the action only asks the server
//(SCR_PlayerController.CVON_PhoneLineRequest), which checks it all again.
class CVON_PhoneLineSegmentAction: SCR_ScriptedUserAction
{
	//What is in our hand, looked up at most twice a second rather than every frame the wire is on screen
	protected bool m_bHoldsTool;
	protected bool m_bHoldsSpool;
	protected float m_fNextHandCheck;

	//------------------------------------------------------------------------------------------------
	protected void RefreshHands(CVON_TelephoneNetworkComponent network, IEntity user)
	{
		float now = GetGame().GetWorld().GetWorldTime();
		if (now < m_fNextHandCheck)
			return;

		m_fNextHandCheck = now + 500;
		m_bHoldsTool = network.HoldsEntrenchingTool(user);
		m_bHoldsSpool = network.FindHeldSpool(user) != null;
	}

	//------------------------------------------------------------------------------------------------
	//What this piece of wire offers us right now: a CVON_EPhoneLineRequest, or -1 for nothing
	protected int GetRequest(IEntity user, out int lineId, out int segment)
	{
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		IEntity owner = GetOwner();
		if (!network || !owner || !user)
			return -1;

		CVON_PhoneLineSegmentComponent piece = CVON_PhoneLineSegmentComponent.Cast(owner.FindComponent(CVON_PhoneLineSegmentComponent));
		if (!piece)
			return -1;

		lineId = piece.GetLineId();
		segment = piece.GetSegment();
		CVON_PhoneLine line = network.FindLine(lineId);
		if (!line)
			return -1;

		RefreshHands(network, user);
		if (m_bHoldsTool && line.IsLive())
			return CVON_EPhoneLineRequest.CUT;

		if (!m_bHoldsSpool)
			return -1;

		if (line.IsLooseEnd())
		{
			if (segment == line.GetSegmentCount() - 1 && !network.GetCarriedLine(SCR_PlayerController.GetLocalPlayerId()))
				return CVON_EPhoneLineRequest.PICK_UP_END;
			return -1;
		}

		if (line.m_iCutSegment >= 0 && Math.AbsInt(segment - line.m_iCutSegment) == 1)
			return CVON_EPhoneLineRequest.REPAIR;
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		int lineId, segment;
		int request = GetRequest(pUserEntity, lineId, segment);
		SCR_PlayerController controller = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (request >= 0 && controller)
			controller.CVON_PhoneLineRequest(lineId, segment, request);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!CVON_TelephoneNetworkComponent.IsOnFootAndAlive(user))
			return false;

		int lineId, segment;
		return GetRequest(user, lineId, segment) >= 0;
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		int lineId, segment;
		int request = GetRequest(SCR_PlayerController.GetLocalControlledEntity(), lineId, segment);
		if (request == CVON_EPhoneLineRequest.PICK_UP_END)
			outName = "#CVON-Action_PickUpLine";
		else if (request == CVON_EPhoneLineRequest.REPAIR)
			outName = "#CVON-Action_RepairLine";
		else
			outName = "#CVON-Action_CutLine";
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}
}
