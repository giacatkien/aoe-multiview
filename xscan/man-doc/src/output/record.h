/* Ghi hinh man doc ra file */

static bool has_encoder(const char *id)
{
	const char *have;
	for (size_t i = 0; obs_enum_encoder_types(i, &have); i++)
		if (strcmp(have, id) == 0)
			return true;
	return false;
}

static const char *const encoders[][2] = {
	{"obs_nvenc_h264_tex", "Card NVIDIA (NVENC)"},
	{"h264_texture_amf", "Card AMD"},
	{"obs_qsv11_v2", "Intel QuickSync"},
	{"obs_x264", "CPU (x264, nặng máy hơn)"},
};
#define N_ENC (sizeof(encoders) / sizeof(encoders[0]))

static obs_data_t *encoder_settings(const char *id)
{
	const int level = strcmp(cfg.quality, "high") == 0 ? 18 : strcmp(cfg.quality, "small") == 0 ? 27 : 22;
	obs_data_t *s = obs_data_create();
	if (strcmp(id, "obs_x264") == 0) {
		obs_data_set_string(s, "rate_control", "CRF");
		obs_data_set_int(s, "crf", level);
		obs_data_set_string(s, "preset", "veryfast");
	} else {
		obs_data_set_string(s, "rate_control", "CQP");
		obs_data_set_int(s, "cqp", level);
	}
	obs_data_set_string(s, "profile", "high");
	obs_data_set_int(s, "keyint_sec", 2);
	return s;
}

static ULONGLONG free_bytes(const char *folder)
{
	wchar_t *w = NULL;
	ULARGE_INTEGER left = {.QuadPart = ~0ull};
	os_utf8_to_wcs_ptr(folder, 0, &w);
	if (w && !GetDiskFreeSpaceExW(w, &left, NULL, NULL))
		left.QuadPart = ~0ull;
	bfree(w);
	return left.QuadPart;
}

static bool record_folder(char *out, size_t size)
{
	snprintf(out, size, "%s", cfg.folder);
	if (!*out) {
		char *obs_path = obs_frontend_get_current_record_output_path();
		snprintf(out, size, "%s", obs_path ? obs_path : "");
		bfree(obs_path);
	}
	for (char *c = out; *c; c++)
		if (*c == '\\')
			*c = '/';
	size_t n = strlen(out);
	if (n > 3 && out[n - 1] == '/')
		out[n - 1] = 0;
	return *out && os_mkdirs(out) != MKDIR_ERROR;
}

static void on_rec_stop(void *unused, calldata_t *cd)
{
	UNUSED_PARAMETER(unused);
	InterlockedExchange(&rec_code, (LONG)calldata_int(cd, "code"));
	InterlockedExchange(&rec_done, 1);
}

static void drop_record(void)
{
	obs_output_release(rec.out);
	obs_encoder_release(rec.video);
	obs_encoder_release(rec.audio);
	rec.out = NULL;
	rec.video = rec.audio = NULL;
}

static bool try_record(const char *id)
{
	const bool mkv = strcmp(cfg.format, "mkv") == 0;
	obs_data_t *s = encoder_settings(id);
	obs_data_t *as = obs_data_create();
	obs_data_t *os = obs_data_create();
	obs_data_set_int(as, "bitrate", 192);
	obs_data_set_string(os, "path", rec.path);
	rec.video = obs_video_encoder_create(id, "Màn dọc: hình", s, NULL);
	rec.audio = obs_audio_encoder_create("ffmpeg_aac", "Màn dọc: tiếng", as, 0, NULL);
	rec.out = obs_output_create(mkv ? "ffmpeg_muxer" : "mp4_output", "Màn dọc: ghi hình", os, NULL);
	obs_data_release(s);
	obs_data_release(as);
	obs_data_release(os);
	bool ok = rec.video && rec.audio && rec.out;
	if (ok) {
		obs_encoder_set_video(rec.video, obs_canvas_get_video(canvas));
		obs_encoder_set_audio(rec.audio, obs_get_audio());
		obs_output_set_video_encoder(rec.out, rec.video);
		obs_output_set_audio_encoder(rec.out, rec.audio, 0);
		signal_handler_connect(obs_output_get_signal_handler(rec.out), "stop", on_rec_stop, NULL);
		InterlockedExchange(&rec_code, OBS_OUTPUT_SUCCESS);
		InterlockedExchange(&rec_done, 0);
		ok = obs_output_start(rec.out);
	}
	if (!ok) {
		const char *why = rec.out ? obs_output_get_last_error(rec.out) : NULL;
		warn("khong ghi duoc bang %s: %s", id, why ? why : "khong ro");
		drop_record();
	}
	return ok;
}

static void start_record(void)
{
	if (rec.out || !canvas || !scene)
		return;
	char folder[1024];
	apply_video();
	if (!record_folder(folder, sizeof(folder))) {
		say("Không mở được thư mục lưu video. Hãy chọn thư mục khác trong Thiết lập (nút bánh răng).");
		return;
	}
	if (free_bytes(folder) < 500 * MB) {
		say("Ổ đĩa lưu video chỉ còn %llu MB, không ghi được. Hãy dọn bớt hoặc chọn thư mục khác trong Thiết lập.",
		    free_bytes(folder) / MB);
		return;
	}
	const time_t now = time(NULL);
	char stamp[64];
	strftime(stamp, sizeof(stamp), "%Y-%m-%d %H-%M-%S", localtime(&now));
	const char *ext = strcmp(cfg.format, "mkv") == 0 ? "mkv" : "mp4";
	snprintf(rec.path, sizeof(rec.path), "%s/Màn dọc %s.%s", folder, stamp, ext);
	for (int i = 2; os_file_exists(rec.path) && i < 100; i++)
		snprintf(rec.path, sizeof(rec.path), "%s/Màn dọc %s (%d).%s", folder, stamp, i, ext);

	bool ok = *cfg.encoder && has_encoder(cfg.encoder) && try_record(cfg.encoder);
	for (size_t i = 0; !ok && i < N_ENC; i++)
		if (strcmp(cfg.encoder, encoders[i][0]) != 0 && has_encoder(encoders[i][0]))
			ok = try_record(encoders[i][0]);
	if (!ok) {
		say("Không bắt đầu ghi được. Hãy chọn bộ mã hóa khác trong Thiết lập.");
		return;
	}
	rec.started = rec.checked = GetTickCount64();
	rec.stopping = false;
	*notice = 0;
	info("ghi vao %s bang %s", rec.path, obs_encoder_get_id(rec.video));
}

static void stop_record(void)
{
	if (recording() && !rec.stopping) {
		rec.stopping = true;
		obs_output_stop(rec.out);
	}
}

/* goi moi nhip: don dep khi viec ghi da dung han; `now`: khong cho OBS bao nua */
static void finish_record(bool now)
{
	if (!rec.out || (!now && (!InterlockedCompareExchange(&rec_done, 0, 0) || obs_output_active(rec.out))))
		return;
	const long code = InterlockedCompareExchange(&rec_code, 0, 0);
	const char *why = obs_output_get_last_error(rec.out);
	if (code == OBS_OUTPUT_SUCCESS)
		say("Đã lưu: %s", rec.path);
	else if (code == OBS_OUTPUT_NO_SPACE)
		say("Ổ đĩa đầy nên đã dừng ghi. Phần đã ghi: %s", rec.path);
	else
		say("Việc ghi bị dừng do lỗi %ld%s%s. Phần đã ghi: %s", code, why ? ": " : "", why ? why : "", rec.path);
	drop_record();
}

static void toggle_record(void)
{
	if (rec.out)
		stop_record();
	else
		start_record();
}
