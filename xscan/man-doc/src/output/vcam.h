/* Dua man doc ra camera ao */

static void toggle_vcam(void)
{
	if (vcam_on()) {
		obs_output_stop(vcam);
		return;
	}
	if (!canvas)
		return;
	if (obs_frontend_virtualcam_active()) {
		say("Camera ảo của OBS đang phát màn chính. Windows chỉ có một camera ảo OBS: bấm Stop Virtual Camera ở màn chính trước, rồi bật lại ở đây.");
		return;
	}
	apply_video();
	if (!vcam)
		vcam = obs_output_create("virtualcam_output", "Màn dọc: camera ảo", NULL, NULL);
	if (!vcam) {
		say("Máy chưa có camera ảo của OBS. Hãy chạy lại bộ cài OBS và giữ mục Virtual Camera.");
		return;
	}
	obs_output_set_media(vcam, obs_canvas_get_video(canvas), obs_get_audio());
	if (!obs_output_start(vcam)) {
		say("Không bật được camera ảo. Có thể một cửa sổ OBS khác đang dùng nó.");
		return;
	}
	*notice = 0;
	info("camera ao dang phat man doc");
}
