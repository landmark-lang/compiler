//! Register program-specific metadata once, before global initializers.
//! Offsets are evaluated by the same C compiler that lays out the records.
use super::*;

/// Keep annotation strings and descriptors alive for the entire program.
fn annotations(out: &mut String, key: &str, attrs: &[(String, String)]) -> String {
    if attrs.is_empty() {
        return "NULL,0".into();
    }
    let mut data = vec![];
    for (name, value) in attrs {
        data.push(format!(
            "{{{},{},{},{}}}",
            quote(name),
            name.len(),
            quote(value),
            value.len()
        ));
    }
    *out += &format!(
        "static const lmk_Annotation attrs_{key}[]={{ {} }};\n",
        data.join(",")
    );
    format!("attrs_{key},{}", attrs.len())
}

impl Generator<'_> {
    /// Build the runtime type table from the final specialization set. Use C
    /// layout expressions so offsets include the target compiler's padding.
    pub(super) fn reflection(&self) -> Res<String> {
        let mut out = format!("lmk_table_init({});\n", self.codes.len() + 32);
        for (ty, id) in &self.codes {
            let label = ty.label();
            let c = ty.c();
            out += &format!(
                "lmk_Type type_{id} = lmk_table_initType({}, {}, {id}, sizeof({c}));\n",
                quote(&label),
                label.len()
            );
            let declaration = self.symbols.types.get(&ty.0).map(|&i| self.node(i));
            if let Some(node) = declaration.filter(|n| !n.attributes.is_empty()) {
                annotations(&mut out, &id.to_string(), &node.attributes);
                out += &format!(
                    "type_{id}.annotations=attrs_{id}; type_{id}.annotationCount={};\n",
                    node.attributes.len()
                );
            }
            if let Some(class) = declaration
                .and_then(|n| n.as_class())
                .filter(|c| c.fields > 0)
            {
                let mut fields = vec![];
                let sub = self.sub(ty)?;
                for &fid in &class.children.children {
                    let field = self.node(fid);
                    let Some(v) = field.as_variable() else {
                        continue;
                    };
                    let name = &field.id;
                    let attrs = annotations(&mut out, &format!("{id}_{fid}"), &field.attributes);
                    let t = self.ty(v.data_type.as_ref().unwrap(), &sub)?;
                    let field_ty = t.label();
                    fields.push(format!(
                        "{{{},{},{},{},offsetof({c},f_{name}),sizeof({}),{attrs}}}",
                        quote(name),
                        name.len(),
                        quote(&field_ty),
                        field_ty.len(),
                        t.c()
                    ));
                }
                out+=&format!("static const lmk_ReflectProperty fields_{id}[]={{ {} }};\ntype_{id}.properties=fields_{id}; type_{id}.propertyCount={};\n",fields.join(",\n"),fields.len());
            }
            out += &format!("lmk_table_set({id}, type_{id});\n");
        }
        Ok(out)
    }
}
