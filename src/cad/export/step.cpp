// ISO 10303-21 with the AP214 schema: products holding exact solids, and assemblies
// placing them.
#include "export.hpp"
#include "step_solid.hpp"

namespace daicad {
namespace {

/* One product: what a parent needs to place it. */
struct Product {
    int definition = 0;
    int shape = 0;      /* its shape representation */
    int origin = 0;     /* the placement in it that a parent moves */
};

class Products {
public:
    Products() {
        application_ = out_.add("APPLICATION_CONTEXT('core data for automotive mechanical design processes')");
        out_.add("APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000," +
                 step_ref(application_) + ")");
        product_context_ = out_.add("PRODUCT_CONTEXT(''," + step_ref(application_) + ",'mechanical')");
        definition_context_ = out_.add("PRODUCT_DEFINITION_CONTEXT('part definition'," + step_ref(application_) + ",'design')");
        const int mm = out_.add("(LENGTH_UNIT()NAMED_UNIT(*)SI_UNIT(.MILLI.,.METRE.))");
        const int radian = out_.add("(NAMED_UNIT(*)PLANE_ANGLE_UNIT()SI_UNIT($,.RADIAN.))");
        const int solid_angle = out_.add("(NAMED_UNIT(*)SI_UNIT($,.STERADIAN.)SOLID_ANGLE_UNIT())");
        const int accuracy = out_.add("UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.E-05)," + step_ref(mm) +
                                      ",'distance_accuracy_value','confusion accuracy')");
        space_ = out_.add("(GEOMETRIC_REPRESENTATION_CONTEXT(3)GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((" + step_ref(accuracy) +
                          "))GLOBAL_UNIT_ASSIGNED_CONTEXT((" + step_ref(mm) + "," + step_ref(radian) + "," +
                          step_ref(solid_angle) + "))REPRESENTATION_CONTEXT('Context #1','3D'))");
    }

    Product part(const Part &part) {
        Product made = product(part.name);
        const std::vector<int> solids = write_step_solids(out_, part.brep, part.name);
        std::vector<int> items{ made.origin };
        items.insert(items.end(), solids.begin(), solids.end());
        if (part.look.given) paint(solids, part.look);
        represent(made, "ADVANCED_BREP_SHAPE_REPRESENTATION", part.name, items);
        return made;
    }

    Product assembly(const Assembly &assembly, const Occurrence &group, const std::vector<Product> &parts) {
        struct Placed { const Occurrence *who; Product what; int place; };
        std::vector<Placed> placed;
        for (const Occurrence &o : group.children)
            placed.push_back({ &o, o.part >= 0 ? parts[(size_t)o.part] : this->assembly(assembly, o, parts), 0 });
        Product made = product(group.name);
        std::vector<int> items{ made.origin };
        for (Placed &p : placed) items.push_back(p.place = out_.placement(p.who->pose.move, p.who->pose.cz, p.who->pose.cx));
        represent(made, "SHAPE_REPRESENTATION", group.name, items);
        for (const Placed &p : placed) place(p.who->name, p.what, p.place, made);
        return made;
    }

    bool save(const std::string &title, const std::string &path, std::string *error) const {
        return write_file(path,
                          "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION(('Daidalos CAD'),'2;1');\nFILE_NAME(" +
                              step_quoted(title) +
                              ",'',(''),(''),'Daidalos','Daidalos','');\n"
                              "FILE_SCHEMA(('AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1 1 }'));\nENDSEC;\nDATA;\n" +
                              out_.data() + "ENDSEC;\nEND-ISO-10303-21;\n",
                          error);
    }

private:
    Product product(const std::string &title) {
        const std::string name = step_quoted(title);
        const int item = out_.add("PRODUCT(" + name + "," + name + ",'',(" + step_ref(product_context_) + "))");
        const int formation = out_.add("PRODUCT_DEFINITION_FORMATION('',''," + step_ref(item) + ")");
        Product made;
        made.definition = out_.add("PRODUCT_DEFINITION('design',''," + step_ref(formation) + "," +
                                   step_ref(definition_context_) + ")");
        made.origin = out_.placement(v3(0, 0, 0), v3(0, 0, 1), v3(1, 0, 0));
        return made;
    }

    void represent(Product &product, const char *kind, const std::string &name, const std::vector<int> &items) {
        const int shape = out_.add("PRODUCT_DEFINITION_SHAPE('',''," + step_ref(product.definition) + ")");
        product.shape = out_.add(std::string(kind) + "(" + step_quoted(name) + "," + step_list(items) + "," + step_ref(space_) + ")");
        out_.add("SHAPE_DEFINITION_REPRESENTATION(" + step_ref(shape) + "," + step_ref(product.shape) + ")");
    }

    void place(const std::string &name, const Product &child, int where, const Product &parent) {
        const std::string label = step_quoted(name);
        const int use = out_.add("NEXT_ASSEMBLY_USAGE_OCCURRENCE('" + std::to_string(++uses_) + "'," + label + ",''," +
                                 step_ref(parent.definition) + "," + step_ref(child.definition) + ",$)");
        const int shape = out_.add("PRODUCT_DEFINITION_SHAPE('',''," + step_ref(use) + ")");
        const int move = out_.add("ITEM_DEFINED_TRANSFORMATION('',''," + step_ref(child.origin) + "," + step_ref(where) + ")");
        const int relation = out_.add("(REPRESENTATION_RELATIONSHIP('',''," + step_ref(child.shape) + "," +
                                      step_ref(parent.shape) + ")REPRESENTATION_RELATIONSHIP_WITH_TRANSFORMATION(" +
                                      step_ref(move) + ")SHAPE_REPRESENTATION_RELATIONSHIP())");
        out_.add("CONTEXT_DEPENDENT_SHAPE_REPRESENTATION(" + step_ref(relation) + "," + step_ref(shape) + ")");
    }

    void paint(const std::vector<int> &solids, const Look &look) {
        const int colour = out_.add("COLOUR_RGB(''," + step_real(look.rgb[0]) + "," + step_real(look.rgb[1]) + "," +
                                    step_real(look.rgb[2]) + ")");
        const int fill = out_.add("FILL_AREA_STYLE_COLOUR(''," + step_ref(colour) + ")");
        const int area = out_.add("FILL_AREA_STYLE('',(" + step_ref(fill) + "))");
        std::vector<int> styles{ out_.add("SURFACE_STYLE_FILL_AREA(" + step_ref(area) + ")") };
        if (look.opacity < 1) {
            const int clear = out_.add("SURFACE_STYLE_TRANSPARENT(" + step_real(1 - look.opacity) + ")");
            styles.push_back(out_.add("SURFACE_STYLE_RENDERING_WITH_PROPERTIES(.NORMAL_SHADING.," + step_ref(colour) + ",(" +
                                      step_ref(clear) + "))"));
        }
        const int side = out_.add("SURFACE_SIDE_STYLE(''," + step_list(styles) + ")");
        const int usage = out_.add("SURFACE_STYLE_USAGE(.BOTH.," + step_ref(side) + ")");
        const int style = out_.add("PRESENTATION_STYLE_ASSIGNMENT((" + step_ref(usage) + "))");
        std::vector<int> painted;
        for (int s : solids) painted.push_back(out_.add("STYLED_ITEM('',(" + step_ref(style) + ")," + step_ref(s) + ")"));
        out_.add("MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION(''," + step_list(painted) + "," + step_ref(space_) + ")");
    }

    StepText out_;
    int application_ = 0, product_context_ = 0, definition_context_ = 0, space_ = 0;
    int uses_ = 0;
};

}  // namespace

bool write_step(const Part &part, const std::string &path, std::string *error) {
    Products products;
    products.part(part);
    return products.save(part.name, path, error);
}

bool write_step(const Assembly &assembly, const std::string &path, std::string *error) {
    Products products;
    std::vector<Product> parts;
    for (const Part &p : assembly.parts) parts.push_back(products.part(p));
    products.assembly(assembly, assembly.root, parts);
    return products.save(assembly.root.name, path, error);
}

}  // namespace daicad
