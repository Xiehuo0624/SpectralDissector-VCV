// ============================================================
// panel_layout_lite.inc — 由 plugin/tools/gen_panel.py 生成（勿手改）
// 来源: layout JSON（layout.html 设计器导出）; 坐标 mm2px(75dpi)。
// 部件: sdpanel 主题感知自绘控件（panel.hpp）。
// 标签: sdpanel::LabelWidget（nvgText 真实字体, 2026-08-18 起;
//        SVG 不再生成点阵 path）。
// ============================================================
{
	auto* f = new sdpanel::FrameWidget;
	f->module = module;
	f->box.pos = mm2px(Vec(3.0f, 19.5f));
	f->box.size = mm2px(Vec(65.12f, 47.0f));
	addChild(f);
}
{
	auto* f = new sdpanel::FrameWidget;
	f->module = module;
	f->box.pos = mm2px(Vec(3.0f, 69.5f));
	f->box.size = mm2px(Vec(65.12f, 57.5f));
	addChild(f);
}
addInput(createInputCentered<sdpanel::ThemedPort>(mm2px(Vec(10.5f, 31.0f)), module, SpectralDissectorLiteModule::INPUT_AUDIO));
addParam(createParamCentered<sdpanel::ThemedLogKnob>(mm2px(Vec(24.0f, 31.0f)), module, SpectralDissectorLiteModule::PARAM_BLUR));
{
	auto* w = createParam<sdpanel::ThemedKnob>(mm2px(Vec(24.0f, 42.0f)), module, SpectralDissectorLiteModule::PARAM_CVATT_BLUR);
	w->box.size = mm2px(Vec(7.5f, 7.5f));
	w->box.pos = w->box.pos.minus(w->box.size.div(2.0f));
	addParam(w);
}
addInput(createInputCentered<sdpanel::ThemedPort>(mm2px(Vec(24.0f, 56.0f)), module, SpectralDissectorLiteModule::INPUT_CV_BLUR));
addParam(createParamCentered<sdpanel::ThemedKnob>(mm2px(Vec(37.0f, 31.0f)), module, SpectralDissectorLiteModule::PARAM_STABILITY));
{
	auto* w = createParam<sdpanel::ThemedKnob>(mm2px(Vec(37.0f, 42.0f)), module, SpectralDissectorLiteModule::PARAM_CVATT_STABILITY);
	w->box.size = mm2px(Vec(7.5f, 7.5f));
	w->box.pos = w->box.pos.minus(w->box.size.div(2.0f));
	addParam(w);
}
addInput(createInputCentered<sdpanel::ThemedPort>(mm2px(Vec(37.0f, 56.0f)), module, SpectralDissectorLiteModule::INPUT_CV_STABILITY));
addParam(createParamCentered<sdpanel::ThemedKnob>(mm2px(Vec(50.0f, 31.0f)), module, SpectralDissectorLiteModule::PARAM_SPACING));
{
	auto* w = createParam<sdpanel::ThemedKnob>(mm2px(Vec(50.0f, 42.0f)), module, SpectralDissectorLiteModule::PARAM_CVATT_SPACING);
	w->box.size = mm2px(Vec(7.5f, 7.5f));
	w->box.pos = w->box.pos.minus(w->box.size.div(2.0f));
	addParam(w);
}
addInput(createInputCentered<sdpanel::ThemedPort>(mm2px(Vec(50.0f, 56.0f)), module, SpectralDissectorLiteModule::INPUT_CV_SPACING));
addParam(createParamCentered<sdpanel::ThemedSwitch>(mm2px(Vec(62.5f, 31.0f)), module, SpectralDissectorLiteModule::PARAM_CEPSTRUM));
addParam(createParamCentered<sdpanel::ThemedSwitch>(mm2px(Vec(62.5f, 42.0f)), module, SpectralDissectorLiteModule::PARAM_HPSS));
addOutput(createOutputCentered<sdpanel::ThemedPort>(mm2px(Vec(11.0f, 96.0f)), module, SpectralDissectorLiteModule::OUTPUT_B1));
{
	auto* w = createLightCentered<sdpanel::ThemedLight>(mm2px(Vec(11.0f, 87.0f)), module, SpectralDissectorLiteModule::LIGHT_B1);
	w->setColor(sdpanel::bandColor(0));
	addChild(w);
}
addOutput(createOutputCentered<sdpanel::ThemedPort>(mm2px(Vec(27.0f, 96.0f)), module, SpectralDissectorLiteModule::OUTPUT_B2));
{
	auto* w = createLightCentered<sdpanel::ThemedLight>(mm2px(Vec(27.0f, 87.0f)), module, SpectralDissectorLiteModule::LIGHT_B2);
	w->setColor(sdpanel::bandColor(1));
	addChild(w);
}
addOutput(createOutputCentered<sdpanel::ThemedPort>(mm2px(Vec(43.0f, 96.0f)), module, SpectralDissectorLiteModule::OUTPUT_B3));
{
	auto* w = createLightCentered<sdpanel::ThemedLight>(mm2px(Vec(43.0f, 87.0f)), module, SpectralDissectorLiteModule::LIGHT_B3);
	w->setColor(sdpanel::bandColor(2));
	addChild(w);
}
addOutput(createOutputCentered<sdpanel::ThemedPort>(mm2px(Vec(59.0f, 96.0f)), module, SpectralDissectorLiteModule::OUTPUT_B4));
{
	auto* w = createLightCentered<sdpanel::ThemedLight>(mm2px(Vec(59.0f, 87.0f)), module, SpectralDissectorLiteModule::LIGHT_B4);
	w->setColor(sdpanel::bandColor(3));
	addChild(w);
}
addOutput(createOutputCentered<sdpanel::ThemedPort>(mm2px(Vec(11.0f, 118.5f)), module, SpectralDissectorLiteModule::OUTPUT_B5));
{
	auto* w = createLightCentered<sdpanel::ThemedLight>(mm2px(Vec(11.0f, 110.5f)), module, SpectralDissectorLiteModule::LIGHT_B5);
	w->setColor(sdpanel::bandColor(4));
	addChild(w);
}
addOutput(createOutputCentered<sdpanel::ThemedPort>(mm2px(Vec(27.0f, 118.5f)), module, SpectralDissectorLiteModule::OUTPUT_RES));
{
	auto* w = createLightCentered<sdpanel::ThemedLight>(mm2px(Vec(27.0f, 110.5f)), module, SpectralDissectorLiteModule::LIGHT_RES);
	w->setColor(sdpanel::bandColor(7));
	addChild(w);
}
addOutput(createOutputCentered<sdpanel::ThemedPort>(mm2px(Vec(43.0f, 118.5f)), module, SpectralDissectorLiteModule::OUTPUT_NOISE));
{
	auto* w = createLightCentered<sdpanel::ThemedLight>(mm2px(Vec(43.0f, 110.5f)), module, SpectralDissectorLiteModule::LIGHT_NOISE);
	w->setColor(sdpanel::bandColor(8));
	addChild(w);
}
addOutput(createOutputCentered<sdpanel::ThemedPort>(mm2px(Vec(59.0f, 118.5f)), module, SpectralDissectorLiteModule::OUTPUT_PERC));
{
	auto* w = createLightCentered<sdpanel::ThemedLight>(mm2px(Vec(59.0f, 110.5f)), module, SpectralDissectorLiteModule::LIGHT_PERC);
	w->setColor(sdpanel::bandColor(9));
	addChild(w);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "SPECTRAL DISSECTOR";
	lw->fontSize = 9.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(17.875f, 6.275f));
	lw->box.size = mm2px(Vec(35.37f, 4.403f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "LITE · 26.11.08";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->dim = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(23.859f, 13.452f));
	lw->box.size = mm2px(Vec(23.402f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "IN";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(8.353f, 35.452f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "BLUR";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(20.383f, 19.952f));
	lw->box.size = mm2px(Vec(7.234f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "CV";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(21.853f, 45.952f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "CV IN";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(19.648f, 60.452f));
	lw->box.size = mm2px(Vec(8.704f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "STABILITY";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(29.709f, 19.952f));
	lw->box.size = mm2px(Vec(14.583f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "CV";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(34.853f, 45.952f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "CV IN";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(32.648f, 60.452f));
	lw->box.size = mm2px(Vec(8.704f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "SPACING";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(44.178f, 19.952f));
	lw->box.size = mm2px(Vec(11.643f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "CV";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(47.853f, 45.952f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "CV IN";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(45.648f, 60.452f));
	lw->box.size = mm2px(Vec(8.704f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "N";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(60.807f, 35.452f));
	lw->box.size = mm2px(Vec(3.387f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "HPSS";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(58.883f, 45.952f));
	lw->box.size = mm2px(Vec(7.234f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "BAND OUTPUTS";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->dim = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(26.064f, 73.452f));
	lw->box.size = mm2px(Vec(18.992f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "B1";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(8.853f, 100.452f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "B2";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(24.853f, 100.452f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "B3";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(40.853f, 100.452f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "B4";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(56.853f, 100.452f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "B5";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(8.853f, 122.952f));
	lw->box.size = mm2px(Vec(4.294f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "RES";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(24.118f, 122.952f));
	lw->box.size = mm2px(Vec(5.764f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "NOISE";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(38.648f, 122.952f));
	lw->box.size = mm2px(Vec(8.704f, 3.725f));
	addChild(lw);
}
{
	auto* lw = new sdpanel::LabelWidget;
	lw->text = "PERC";
	lw->fontSize = 7.0f;
	lw->center = true;
	lw->module = module;
	lw->box.pos = mm2px(Vec(55.383f, 122.952f));
	lw->box.size = mm2px(Vec(7.234f, 3.725f));
	addChild(lw);
}
