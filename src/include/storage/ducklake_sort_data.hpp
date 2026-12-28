//===----------------------------------------------------------------------===//
//                         DuckDB
//
// storage/ducklake_sort_data.hpp
//
//
//===----------------------------------------------------------------------===//

#pragma once

#include "duckdb/common/common.hpp"
#include "storage/ducklake_metadata_info.hpp"

namespace duckdb {

class DuckLakeTableEntry;
class ClientContext;
class Expression;
struct BoundOrderByNode;

struct DuckLakeSort {
	//! The bits of a position on the Hilbert curve, which hold one bit of each sort key at least
	static constexpr idx_t HILBERT_POSITION_BITS = 64;

	idx_t sort_id = 0;
	vector<DuckLakeSortFieldInfo> fields;

	//! Build a SQL ORDER BY clause from the bound sort orders, mapping inlined columns
	static string BuildSortOrderSQL(ClientContext &context, const vector<BoundOrderByNode> &orders,
	                                const DuckLakeTableEntry &current_table, const DuckLakeTableEntry &inlined_table,
	                                bool sort_by_hilbert_curve);
	//! Whether a Hilbert curve orders rows by this many sort keys, fewer or more keep the linear order
	static bool FitsHilbertCurve(idx_t sort_key_count) {
		return sort_key_count > 1 && sort_key_count <= HILBERT_POSITION_BITS;
	}
	//! The share of the rows that sort before each row by the key, which spreads any key evenly over 0 to 1
	static unique_ptr<Expression> RankRows(ClientContext &context, BoundOrderByNode key);
	//! Order by the position on the Hilbert curve of the point that the ranks of a row form
	static BoundOrderByNode OrderByHilbertCurve(ClientContext &context, vector<unique_ptr<Expression>> ranks);
};

} // namespace duckdb
