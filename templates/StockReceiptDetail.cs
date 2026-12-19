using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class StockReceiptDetail
    {
        public Guid ItemId { get; set; }
        public string ItemName { get; set; }
        public int QuantityReceived { get; set; }
        public int QuantityOnHand { get; set; }
        public decimal UnitCost { get; set; }
        public decimal TotalCost { get; set; }
    }
}
