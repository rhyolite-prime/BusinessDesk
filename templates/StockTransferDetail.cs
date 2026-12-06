using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class StockTransferDetail
    {
        public Guid ItemId { get; set; }
        
        public string Sku { get; set; }

        public string ItemName { get; set; }

        public string UnitOfMeasure { get; set; } // e.g., "Pcs", "Box", "Kg"

        public int QuantityTransferred { get; set; }

        public decimal UnitCost { get; set; }

        public decimal TotalCost => QuantityTransferred * UnitCost;

        public string BatchNumber { get; set; }
    }
}
