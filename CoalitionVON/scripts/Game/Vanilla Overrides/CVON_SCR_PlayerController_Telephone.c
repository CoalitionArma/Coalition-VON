//Telephones and phone lines: what a player asks the server to do (CVON_TelephoneActions.c), checked and
//carried out by CVON_TelephoneNetworkComponent
modded class SCR_PlayerController
{
	//Pick up or hang up a receiver, lay or connect a line, or disconnect a telephone's lines (CVON_EPhoneRequest)
	//==========================================================================================================================================================================
	void CVON_PhoneRequest(RplId phoneId, int request)
	{
		Rpc(RpcAsk_CVON_PhoneRequest, phoneId, request);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RpcAsk_CVON_PhoneRequest(RplId phoneId, int request)
	{
		IEntity user = GetControlledEntity();
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (!user || !network)
			return;

		RplComponent phoneRpl = RplComponent.Cast(Replication.FindItem(phoneId));
		if (!phoneRpl || !phoneRpl.GetEntity())
			return;

		CVON_TelephoneComponent phone = CVON_TelephoneComponent.Cast(phoneRpl.GetEntity().FindComponent(CVON_TelephoneComponent));
		if (phone)
			network.HandlePhoneRequest(GetPlayerId(), user, phone, request);
	}

	//Cut or repair a piece of phone line, or pick up a dropped line's end (CVON_EPhoneLineRequest)
	//==========================================================================================================================================================================
	void CVON_PhoneLineRequest(int lineId, int segment, int request)
	{
		Rpc(RpcAsk_CVON_PhoneLineRequest, lineId, segment, request);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RpcAsk_CVON_PhoneLineRequest(int lineId, int segment, int request)
	{
		IEntity user = GetControlledEntity();
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (user && network)
			network.HandleLineRequest(GetPlayerId(), user, lineId, segment, request);
	}

	//Server: tell this player something about their telephone or line. The text is a string table id
	//("#CVON-Hint_..."), put into the player's own language on their machine; param fills its %1.
	//==========================================================================================================================================================================
	void CVON_PhoneHint(string text, int param = 0)
	{
		Rpc(RpcDo_CVON_PhoneHint, text, param);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	void RpcDo_CVON_PhoneHint(string text, int param)
	{
		SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate(text, param), "Coalition VON", 5);
	}
}
