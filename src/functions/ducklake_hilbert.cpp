#include "duckdb/common/exception/binder_exception.hpp"
#include "duckdb/common/vector/flat_vector.hpp"
#include "duckdb/function/scalar_function.hpp"

namespace duckdb {

//! The bits of a position on the curve, which the coordinates share
static constexpr idx_t HILBERT_POSITION_BITS = 64;
static constexpr idx_t MAX_COORDINATE_BITS = 32;

//! All bits set when the bit of a value at a level is set, to select without a branch that the data decides
static uint64_t BitMask(uint64_t value, idx_t level) {
	return uint64_t(0) - ((value >> level) & 1);
}

//! Position on the Hilbert curve of a point, by the transform of Skilling (2004) that overwrites its coordinates
static uint64_t HilbertIndex(vector<uint64_t> &point, idx_t bits) {
	// every step changes the first coordinate, which a variable of its own keeps out of memory
	uint64_t first = point.front();
	for (idx_t level = bits - 1; level > 0; level--) {
		const uint64_t lower_bits = (uint64_t(1) << level) - 1;
		first ^= lower_bits & BitMask(first, level);
		for (auto coordinate = point.begin() + 1; coordinate != point.end(); coordinate++) {
			// a set bit inverts the lower bits of the first coordinate, a clear one exchanges them
			const uint64_t inverted = lower_bits & BitMask(*coordinate, level);
			const uint64_t exchanged = (first ^ *coordinate) & (lower_bits ^ inverted);
			first ^= inverted ^ exchanged;
			*coordinate ^= exchanged;
		}
	}
	point.front() = first;
	for (idx_t dimension = 1; dimension < point.size(); dimension++) {
		point[dimension] ^= point[dimension - 1];
	}
	uint64_t flipped_bits = 0;
	for (idx_t level = bits - 1; level > 0; level--) {
		flipped_bits ^= ((uint64_t(1) << level) - 1) & BitMask(point.back(), level);
	}
	// the bits of the coordinates interleave, the first coordinate first
	uint64_t index = 0;
	for (idx_t level = bits; level-- > 0;) {
		for (auto coordinate : point) {
			index = (index << 1) | (((coordinate ^ flipped_bits) >> level) & 1);
		}
	}
	return index;
}

//! The cell of a value among the cells of equal width that split 0 to 1, a value beyond them takes the nearest
static uint64_t ToCoordinate(double value, idx_t bits) {
	// NaN is not greater than zero either
	if (!(value > 0)) {
		return 0;
	}
	const uint64_t cell_count = uint64_t(1) << bits;
	if (value >= 1) {
		return cell_count - 1;
	}
	return static_cast<uint64_t>(value * static_cast<double>(cell_count));
}

static unique_ptr<FunctionData> HilbertBind(BindScalarFunctionInput &input) {
	const idx_t dimensions = input.GetArguments().size();
	if (dimensions > HILBERT_POSITION_BITS) {
		throw BinderException("ducklake_hilbert supports at most %d coordinates, got %d", HILBERT_POSITION_BITS,
		                      dimensions);
	}
	return nullptr;
}

static void HilbertFunction(DataChunk &args, ExpressionState &state, Vector &result) {
	const idx_t dimensions = args.ColumnCount();
	const idx_t count = args.size();
	const idx_t bits = MinValue<idx_t>(HILBERT_POSITION_BITS / dimensions, MAX_COORDINATE_BITS);

	vector<VectorIterator<double>> coordinates;
	for (auto &coordinate : args.data) {
		coordinates.emplace_back(coordinate.Values<double>());
	}
	vector<uint64_t> point(dimensions);
	auto writer = FlatVector::Writer<uint64_t>(result, count);
	for (idx_t row = 0; row < count; row++) {
		bool is_null = false;
		for (idx_t dimension = 0; dimension < dimensions; dimension++) {
			auto coordinate = coordinates[dimension][row];
			if (!coordinate.IsValid()) {
				is_null = true;
				break;
			}
			point[dimension] = ToCoordinate(coordinate.GetValue(), bits);
		}
		if (is_null) {
			writer.WriteNull();
			continue;
		}
		writer.WriteValue(HilbertIndex(point, bits));
	}
}

ScalarFunction DuckLakeHilbertFunction() {
	ScalarFunction function("ducklake_hilbert", {LogicalType::DOUBLE}, LogicalType::UBIGINT, HilbertFunction,
	                        HilbertBind);
	function.GetSignature().AddArgs("coordinates", LogicalType::DOUBLE);
	return function;
}

} // namespace duckdb
