package parser

import lmc_config "lmc/config"

/** Utility function used to parse a namespace using its ID. It is worth noting that this simplifies the process a whole lot. */
func (lmkParser *LmkParser) parseNamespace(namespaceId string) *LmkAst {
	lmc_config.PrintWarning(namespaceId)
	lmc_config.PrintWarning(lmkParser.Tokens[0].Value)
	return nil
}
