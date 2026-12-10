//Telephone and phone line requests to the server, carried out by CVON_TelephoneNetworkComponent
modded class SCR_PlayerController
{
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

	//==========================================================================================================================================================================
	void CVON_PhoneLineStatus()
	{
		Rpc(RpcAsk_CVON_PhoneLineStatus);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	void RpcAsk_CVON_PhoneLineStatus()
	{
		CVON_TelephoneNetworkComponent network = CVON_TelephoneNetworkComponent.GetInstance();
		if (network)
			network.HandleLineStatus(GetPlayerId());
	}

	//Server: text is a string table id, translated on the player's machine; param and param2 fill %1 and %2
	//==========================================================================================================================================================================
	void CVON_PhoneHint(string text, int param = 0, int param2 = 0)
	{
		Rpc(RpcDo_CVON_PhoneHint, text, param, param2);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	void RpcDo_CVON_PhoneHint(string text, int param, int param2)
	{
		SCR_HintManagerComponent.ShowCustomHint(WidgetManager.Translate(text, param, param2), "Coalition VON", 5);
	}
}
