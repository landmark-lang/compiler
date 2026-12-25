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
    /// Emit one builder per ID so the switch needs stack space only for
    /// the selected record, even in a debug build with address sanitization.
    pub(super) fn emit_lookup(&mut self) -> Res<()> {
        if !self.seen.contains("lm_type_lookup") {
            return Ok(());
        }
        let result = Ty::of("Option", Ty::simple("TypeInfo")).c();
        let mut dispatch = format!("static {result} lm_type_lookup(int64_t id){{switch(id){{\n");
        for id in 32..self.symbols.registry.capacity() {
            let ty = self
                .symbols
                .registry
                .lookup(id)
                .ok_or("Unregistered reflection ID")?;
            let value = self.constant(self.semantics().describe(&ty)?);
            self.body+=&format!("static {result} lm_info_{id}(void){{return ({result}){{.tag=1,.data.v_Some.p0={}}};}}\n",value.code);
            dispatch += &format!("case {id}:return lm_info_{id}();\n");
        }
        self.body += &format!("{dispatch}default:return ({result}){{0}};}}}}\n");
        Ok(())
    }

    /// Build the runtime type table from the final specialization set. Use C
    /// layout expressions so offsets include the target compiler's padding.
    pub(super) fn reflection(&self) -> Res<String> {
        let mut out = format!("lmk_table_init({});\n", self.symbols.registry.capacity());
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
            let mut methods = vec![];
            for mid in self.semantics().methods(ty) {
                let method = self.node(mid);
                let attrs =
                    annotations(&mut out, &format!("method_{id}_{mid}"), &method.attributes);
                // The runtime's erased callback ABI cannot safely invoke an
                // arbitrary specialized function. Expose metadata only.
                methods.push(format!(
                    "{{{},{},NULL,{attrs}}}",
                    quote(&method.id),
                    method.id.len()
                ));
            }
            if !methods.is_empty() {
                out+=&format!("static const lmk_ReflectMethod methods_{id}[]={{ {} }};\ntype_{id}.methods=methods_{id}; type_{id}.methodCount={};\n",methods.join(","),methods.len());
            }
            if self.is_enum(ty) {
                for (name, _) in self.variants(ty)? {
                    let vid = self.symbols.registry.variant(ty, &name);
                    let variant = format!("{label}::{name}");
                    out+=&format!("lmk_table_set({vid},lmk_table_initType({},{},{vid},sizeof((({c}*)0)->data.v_{name})));\n",quote(&variant),variant.len());
                }
            }
            out += &format!("lmk_table_set({id}, type_{id});\n");
        }
        Ok(out)
    }
}
