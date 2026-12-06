using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class MonthlyProfit
    {
        public string Month { get; set; }
        public decimal TotalProfit { get; set; }
        public Guid BranchId { get; set; }
        public string BranchName { get; set; }
        public decimal TotalCustomersServed { get; set; }

    }
}
