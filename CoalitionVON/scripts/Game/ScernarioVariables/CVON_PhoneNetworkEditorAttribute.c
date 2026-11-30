//Game Master attribute on a field telephone: its pre-wired network. Telephones with the same number
//above 0 are connected without a phone line; 0 means a line has to be laid to it.
[BaseContainerProps(), SCR_BaseEditorAttributeCustomTitle()]
class CVON_PhoneNetworkEditorAttribute: SCR_BaseValueListEditorAttribute
{
	//------------------------------------------------------------------------------------------------
	protected CVON_TelephoneComponent GetPhone(Managed item)
	{
		SCR_EditableEntityComponent editable = SCR_EditableEntityComponent.Cast(item);
		if (!editable || !editable.GetOwner())
			return null;

		return CVON_TelephoneComponent.Cast(editable.GetOwner().FindComponent(CVON_TelephoneComponent));
	}

	//------------------------------------------------------------------------------------------------
	override SCR_BaseEditorAttributeVar ReadVariable(Managed item, SCR_AttributesManagerEditorComponent manager)
	{
		CVON_TelephoneComponent phone = GetPhone(item);
		if (!phone)
			return null;

		return SCR_BaseEditorAttributeVar.CreateFloat(phone.m_iPrewiredNetwork);
	}

	//------------------------------------------------------------------------------------------------
	override void WriteVariable(Managed item, SCR_BaseEditorAttributeVar var, SCR_AttributesManagerEditorComponent manager, int playerID)
	{
		CVON_TelephoneComponent phone = GetPhone(item);
		if (!var || !phone)
			return;

		int network = Math.Round(var.GetFloat());
		phone.SetPrewiredNetworkServer(network);
	}
}
