function eb(s) {
	return document.getElementById(s);
}
function sp(i) {
	eb(i).type = (eb(i).type === 'text' ? 'password' : 'text');
}
function hideStaticIpGroup() {
	eb('staticIpGroup').style.display = eb('staticIpEnabled').checked ? 'block' : 'none';
}
function hideMqttGroup() {
	eb('mqttGroup').style.display = eb('mqttEnabled').checked ? 'block' : 'none';
}
function disableBtn(btnid) {
	var b=eb(btnid);
	if (b){
		b.disabled = true;
		b.textContent = 'Uploading firmware...';
	}
	return false;
}
