using Castle.MicroKernel.SubSystems.Conversion;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class StockReceipt : Abp.Domain.Entities.Auditing.FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        public bool AddAsInventory { get; set; }
        public Guid MerchantId { get; set; }
        [MaxLength(100)]
        public string MerchantName { get; set; }
        public DateTime DateReceived { get; set; }
        [MaxLength(20)]
        public string BatchNumber { get; set; }
        [MaxLength(30)]
        public string GrvNumber { get; set; }
        public Guid CurrencyId { get; set; }
        [MaxLength(10)]
        public string CurrencyCode { get; set; }
        public decimal BuyRate { get; set; }
        public Guid BranchId { get; set; }
        [MaxLength(100)]
        public string BranchName { get; set; }
        [MaxLength(30)]
        public string ModeOfPayment { get; set; }
        [MaxLength(35)]
        public string ChequeNo { get; set; }
        public decimal Total { get; set; }
        [Column(TypeName = "jsonb")] public List<StockReceiptDetail> StockReceiptDetail { get; set; }
        public int TenantId { get; set; }
    }
}
