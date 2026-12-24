// The friction and torque rows of the Rigidbody inspector.

static void draw_surface_fields(dai_editor_ui *p, dai_node_desc &r) {
    // Entry 0 is "no preset", the rest follow dai_surface_name().
    static const char *names[16] = { "Custom" };
    const int count = 1 + (int)dai_surface_count();
    for (int i = 1; i < count; ++i) names[i] = dai_surface_name((uint32_t)i - 1);
    int chosen = 0;
    for (int i = 1; i < count; ++i)
        if (!std::strcmp(r.surface, names[i])) chosen = i;
    if (dai_ui_option(p->ui, "Surface", &chosen, names, count))
        std::snprintf(r.surface, sizeof(r.surface), "%s", chosen > 0 ? names[chosen] : "");
    dai_ui_help(p->ui, "A named surface decides all friction values and the tyre grip.");

    if (!r.surface[0]) {
        dai_ui_num_field(p->ui, "Friction", &r.friction, 0.005f, 0.0f, 10.0f, "friction");
        dai_ui_help(p->ui, "Static coefficient mu, not a percentage. 0 = default 0.6, "
                           "1.0 = rubber. Combined with the other body's mu.");
        dai_ui_num_field(p->ui, "Sliding", &r.friction_kinetic, 0.005f, 0.0f, 10.0f, "kinetic");
        dai_ui_help(p->ui, "Coefficient while sliding. 0 = same as Friction.");
        dai_ui_num_field(p->ui, "Rolling", &r.friction_rolling, 0.001f, 0.0f, 1.0f, "rolling");
        dai_ui_help(p->ui, "Slows whatever rolls on or with this body. 0 = none.");
    }
    dai_ui_num_vec3(p->ui, "Torque", &r.torque.x, 0.5f);
    dai_ui_help(p->ui, "Lasting torque in N*m, world axes. Turns a dynamic body.");
}
